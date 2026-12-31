#include "engine/Output.h"

#include <algorithm>

namespace rig::engine
{
void Output::prepare(double sampleRate) noexcept
{
    level_.prepare(sampleRate, 0.03, gain_.load(std::memory_order_relaxed));
    mute_.prepare(sampleRate, 0.02, 0.0f);
    gate_.prepare(sampleRate, 0.02, 0.0f); // always fades in from silence
    limiter_.prepare(sampleRate);
    peak_.take();
    silent_.store(true, std::memory_order_release);
}

void Output::process(std::span<float> left, std::span<float> right, std::span<const float> addLeft,
                     std::span<const float> addRight) noexcept RIG_NONBLOCKING
{
    level_.setTarget(gain_.load(std::memory_order_relaxed));
    const bool muted = muted_.load(std::memory_order_relaxed);
    const bool open = !stopping_.load(std::memory_order_relaxed);
    mute_.setTarget(muted ? 0.0f : 1.0f);
    gate_.setTarget(open ? 1.0f : 0.0f);
    float loudest = 0.0f;
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float level = level_.next() * mute_.next();
        float l = left[i] * level + (i < addLeft.size() ? addLeft[i] : 0.0f);
        float r = right[i] * level + (i < addRight.size() ? addRight[i] : 0.0f);
        limiter_.process(l, r);
        const float gate = gate_.next();
        left[i] = l * gate;
        right[i] = r * gate;
        loudest = std::max({loudest, std::fabs(left[i]), std::fabs(right[i])});
    }
    peak_.raise(loudest);
    const bool nothing = muted && !mute_.moving() && loudest == 0.0f;
    silent_.store((!open && !gate_.moving()) || nothing, std::memory_order_release);
}
} // namespace rig::engine
