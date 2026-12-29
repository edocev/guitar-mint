#include "engine/Output.h"

#include <algorithm>

namespace rig::engine
{
void Output::prepare(double sampleRate) noexcept
{
    level_.prepare(sampleRate, 0.03, gain_.load(std::memory_order_relaxed));
    gate_.prepare(sampleRate, 0.02, 0.0f); // always fades in from silence
    limiter_.prepare(sampleRate);
    peak_.take();
    silent_.store(true, std::memory_order_release);
}

void Output::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    level_.setTarget(gain_.load(std::memory_order_relaxed));
    const bool open = !muted_.load(std::memory_order_relaxed) && !stopping_.load(std::memory_order_relaxed);
    gate_.setTarget(open ? 1.0f : 0.0f);
    float loudest = 0.0f;
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float level = level_.next();
        float l = left[i] * level;
        float r = right[i] * level;
        limiter_.process(l, r);
        const float gate = gate_.next();
        left[i] = l * gate;
        right[i] = r * gate;
        loudest = std::max({loudest, std::fabs(left[i]), std::fabs(right[i])});
    }
    peak_.raise(loudest);
    silent_.store(!open && !gate_.moving(), std::memory_order_release);
}
} // namespace rig::engine
