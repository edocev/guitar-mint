#include "engine/GuitarEngine.h"

#include <algorithm>
#include <cmath>

namespace rig::engine
{
float GuitarEngine::volumeGain(float percent) noexcept
{
    const float v = std::isfinite(percent) ? std::clamp(percent, 0.0f, 100.0f) / 100.0f : 0.0f;
    return 4.0f * v * v;
}

void GuitarEngine::prepare(double sampleRate, std::size_t maxBlock)
{
    rack_.prepare(sampleRate);
    tuner_.prepare(sampleRate);
    output_.prepare(sampleRate);
    input_.take();
    left_.fill(0.0f);
    right_.fill(0.0f);
    at_ = 0;
    buffered_.store(maxBlock % dsp::tick != 0, std::memory_order_relaxed);
}

void GuitarEngine::process(std::span<const float> input, std::span<float> left, std::span<float> right) noexcept
    RIG_NONBLOCKING
{
    const std::size_t frames = std::min({input.size(), left.size(), right.size()});
    float loudest = 0.0f;
    const auto clean = [&](float x) noexcept
    {
        const float dry = std::isfinite(x) ? std::clamp(x, -4.0f, 4.0f) : 0.0f;
        loudest = std::max(loudest, std::fabs(dry));
        tuner_.push(dry);
        return dry;
    };
    if (buffered_.load(std::memory_order_relaxed))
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
    input_.raise(loudest);
    std::array<float, dsp::tick> musicLeft{};
    std::array<float, dsp::tick> musicRight{};
    for (std::size_t from = 0; from < frames; from += dsp::tick)
    {
        const std::size_t count = std::min(dsp::tick, frames - from);
        const std::span<float> l = std::span(musicLeft).first(count);
        const std::span<float> r = std::span(musicRight).first(count);
        music_.pull(l, r);
        output_.process(left.subspan(from, count), right.subspan(from, count), l, r);
    }
}
} // namespace rig::engine
