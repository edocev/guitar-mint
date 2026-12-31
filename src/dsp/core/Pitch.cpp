#include "dsp/core/Pitch.h"

#include <vector>

namespace rig::dsp
{
void PitchTap::prepare(double sampleRate) noexcept
{
    skip_ = static_cast<std::size_t>(std::max(1.0, std::round(sampleRate / 12000.0)));
    rate_.store(sampleRate / static_cast<double>(skip_), std::memory_order_relaxed);
    const Design design(sampleRate);
    smooth_[0].set(design.lowPass(1400.0f, 0.54f));
    smooth_[1].set(design.lowPass(1400.0f, 1.31f));
    for (Biquad& filter : smooth_)
    {
        filter.reset();
    }
    at_ = 0;
    written_.store(0, std::memory_order_release);
}

void PitchTap::push(float x) noexcept RIG_NONBLOCKING
{
    const float y = smooth_[1].process(smooth_[0].process(x));
    if (++at_ >= skip_)
    {
        at_ = 0;
        const std::size_t n = written_.load(std::memory_order_relaxed);
        ring_[n % size].store(y, std::memory_order_release);
        written_.store(n + 1, std::memory_order_release);
    }
}

bool PitchTap::read(std::array<float, window>& to) const noexcept
{
    const std::size_t end = written_.load(std::memory_order_acquire);
    if (end < window)
    {
        return false;
    }
    for (std::size_t i = 0; i < window; ++i)
    {
        to[i] = ring_[(end - window + i) % size].load(std::memory_order_acquire);
    }
    const std::size_t now = written_.load(std::memory_order_acquire);
    return now >= end && now - end < size - window; // otherwise the writer has caught up with us
}

std::optional<float> findPitch(std::span<const float> samples, double rate, double lowest)
{
    const std::size_t half = samples.size() / 2;
    const auto shortest = static_cast<std::size_t>(rate / 1000.0);
    const auto longest = std::min(half, static_cast<std::size_t>(rate / lowest));
    double energy = 0.0;
    for (const float s : samples)
    {
        energy += static_cast<double>(s) * static_cast<double>(s);
    }
    if (energy / static_cast<double>(std::max<std::size_t>(1, samples.size())) < 1e-7 ||
        longest < shortest + 3) // -70 dB
    {
        return std::nullopt;
    }
    // 1 where the signal repeats itself exactly after `lag`, 0 where it is unrelated.
    std::vector<double> likeness(longest + 1, 0.0);
    for (std::size_t lag = 1; lag <= longest; ++lag)
    {
        double product = 0.0;
        double power = 0.0;
        for (std::size_t i = 0; i + lag < samples.size(); ++i)
        {
            const auto a = static_cast<double>(samples[i]);
            const auto b = static_cast<double>(samples[i + lag]);
            product += a * b;
            power += a * a + b * b;
        }
        likeness[lag] = power > 0.0 ? 2.0 * product / power : 0.0;
    }
    // Skip the peak at zero, then take the first peak nearly as high as the best: later ones are octaves below.
    std::size_t start = 1;
    while (start < longest && likeness[start] > 0.0)
    {
        ++start;
    }
    start = std::max(start, shortest);
    double best = 0.0;
    for (std::size_t lag = start; lag < longest; ++lag)
    {
        best = std::max(best, likeness[lag]);
    }
    if (best < 0.85)
    {
        return std::nullopt;
    }
    for (std::size_t lag = std::max<std::size_t>(start, 2); lag < longest; ++lag)
    {
        const double before = likeness[lag - 1];
        const double here = likeness[lag];
        const double after = likeness[lag + 1];
        if (here > 0.93 * best && here >= before && here > after)
        {
            const double curve = before - 2.0 * here + after;
            const double shift = curve < 0.0 ? 0.5 * (before - after) / curve : 0.0;
            return static_cast<float>(rate / (static_cast<double>(lag) + shift));
        }
    }
    return std::nullopt;
}

float centsBetween(float hz, float target) noexcept
{
    return 1200.0f * std::log2(hz / target);
}

StringTuning nearestString(float hz, std::span<const float> tuning) noexcept
{
    StringTuning best{0, centsBetween(hz, tuning[0])};
    for (std::size_t i = 1; i < tuning.size(); ++i)
    {
        const float cents = centsBetween(hz, tuning[i]);
        if (std::fabs(cents) < std::fabs(best.cents))
        {
            best = {static_cast<int>(i), cents};
        }
    }
    return best;
}
} // namespace rig::dsp
