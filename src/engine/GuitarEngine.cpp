#include "engine/GuitarEngine.h"

#include <algorithm>
#include <cmath>

namespace rig::engine
{
namespace
{
/// Only the audio thread raises a peak and only the reader clears it. A clear in between is retried.
void raise(std::atomic<float>& peak, float value) noexcept RIG_NONBLOCKING
{
    float seen = peak.load(std::memory_order_relaxed);
    if (value > seen && !peak.compare_exchange_strong(seen, value, std::memory_order_relaxed) && value > seen)
    {
        peak.store(value, std::memory_order_relaxed);
    }
}
} // namespace

float GuitarEngine::volumeGain(float percent) noexcept
{
    const float v = std::isfinite(percent) ? std::clamp(percent, 0.0f, 100.0f) / 100.0f : 0.0f;
    return 4.0f * v * v;
}

void GuitarEngine::setVolume(float percent) noexcept
{
    volume_.store(volumeGain(percent), std::memory_order_relaxed);
}

void GuitarEngine::prepare(double sampleRate, std::size_t maxBlock)
{
    rack_.prepare(sampleRate);
    tuner_.prepare(sampleRate);
    left_.fill(0.0f);
    right_.fill(0.0f);
    at_ = 0;
    buffered_ = maxBlock % dsp::tick != 0;
    level_.prepare(sampleRate, 0.03, volume_.load(std::memory_order_relaxed));
    gate_.prepare(sampleRate, 0.02, 0.0f); // always fades in from silence
    limiter_.prepare(sampleRate);
    inputPeak_.store(0.0f, std::memory_order_relaxed);
    outputPeak_.store(0.0f, std::memory_order_relaxed);
    silent_.store(true, std::memory_order_release);
}

void GuitarEngine::process(std::span<const float> input, std::span<float> left, std::span<float> right) noexcept
    RIG_NONBLOCKING
{
    level_.setTarget(volume_.load(std::memory_order_relaxed));
    const bool open = !muted_.load(std::memory_order_relaxed) && !stopping_.load(std::memory_order_relaxed);
    gate_.setTarget(open ? 1.0f : 0.0f);

    const std::size_t frames = std::min({input.size(), left.size(), right.size()});
    float loudestIn = 0.0f;
    float loudestOut = 0.0f;
    const auto clean = [&](float x) noexcept
    {
        const float dry = std::isfinite(x) ? std::clamp(x, -4.0f, 4.0f) : 0.0f;
        loudestIn = std::max(loudestIn, std::fabs(dry));
        tuner_.push(dry);
        return dry;
    };
    if (buffered_)
    {
        for (std::size_t i = 0; i < frames; ++i)
        {
            left[i] = left_[at_];
            right[i] = right_[at_];
            left_[at_] = right_[at_] = clean(input[i]);
            if (++at_ == dsp::tick)
            {
                at_ = 0;
                rack_.process(left_, right_);
            }
        }
    }
    else
    {
        for (std::size_t from = 0; from < frames; from += dsp::tick)
        {
            const std::size_t count = std::min(dsp::tick, frames - from);
            for (std::size_t i = from; i < from + count; ++i)
            {
                left[i] = right[i] = clean(input[i]);
            }
            rack_.process(left.subspan(from, count), right.subspan(from, count));
        }
    }
    for (std::size_t i = 0; i < frames; ++i)
    {
        const float level = level_.next();
        float l = left[i] * level;
        float r = right[i] * level;
        limiter_.process(l, r);
        const float gate = gate_.next();
        left[i] = l * gate;
        right[i] = r * gate;
        loudestOut = std::max({loudestOut, std::fabs(left[i]), std::fabs(right[i])});
    }
    raise(inputPeak_, loudestIn);
    raise(outputPeak_, loudestOut);
    silent_.store(!open && !gate_.moving(), std::memory_order_release);
}
} // namespace rig::engine
