#include "dsp/core/Pitch.h"

#include <complex>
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

namespace
{
/// The size of one sine in the sound, faded at both ends so that its neighbours do not count.
double strength(std::span<const float> samples, double rate, double hz)
{
    std::complex<double> sum = 0.0;
    const auto length = static_cast<double>(samples.size());
    for (std::size_t i = 0; i < samples.size(); ++i)
    {
        const auto t = static_cast<double>(i);
        const double fade = 1.0 - std::cos(2.0 * std::numbers::pi * t / length);
        sum += static_cast<double>(samples[i]) * std::polar(fade, -2.0 * std::numbers::pi * hz * t / rate);
    }
    return 2.0 * std::abs(sum) / length;
}

bool isNote(std::span<const float> samples, double rate, double hz, double loudness)
{
    for (const double mains : {50.0, 60.0, 100.0, 120.0, 150.0, 180.0}) // all more than 30 cents from a note in tune
    {
        if (loudness < 0.003 && std::fabs(hz / mains - 1.0) < 0.007) // -50 dB
        {
            return false;
        }
    }
    // Strings that sound together repeat at a low pitch which none of them plays.
    return strength(samples, rate, hz) > 0.01 * loudness;
}
} // namespace

std::optional<float> findPitch(std::span<const float> samples, double rate)
{
    const std::size_t half = samples.size() / 2;
    const auto shortest = static_cast<std::size_t>(rate / 1000.0);
    const auto longest = std::min(half, static_cast<std::size_t>(rate / 25.0));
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
            const double loudness = std::sqrt(energy / static_cast<double>(samples.size()));
            std::size_t at = lag;
            // On a thick string the octave can drown its own lowest tone. Then there is something at half the pitch,
            // and at one and a half: more than another string gives that only rings along.
            const double below = 0.5 * rate / static_cast<double>(lag);
            if (2 * lag + 2 < longest && strength(samples, rate, below) > 0.08 * loudness &&
                strength(samples, rate, 3.0 * below) > 0.04 * loudness)
            {
                const auto from = likeness.begin() + static_cast<std::ptrdiff_t>(2 * lag - 2);
                at = static_cast<std::size_t>(std::max_element(from, from + 5) - likeness.begin());
            }
            const double left = likeness[at - 1];
            const double right = likeness[at + 1];
            const double curve = left - 2.0 * likeness[at] + right;
            const double shift = curve < 0.0 ? std::clamp(0.5 * (left - right) / curve, -1.0, 1.0) : 0.0;
            const double hz = rate / (static_cast<double>(at) + shift);
            return isNote(samples, rate, hz, loudness) ? std::optional(static_cast<float>(hz)) : std::nullopt;
        }
    }
    return std::nullopt;
}

float centsFrom(float hz, int number) noexcept
{
    return 1200.0f * std::log2(hz / 440.0f) - 100.0f * static_cast<float>(number - 69);
}

Note nearestNote(float hz) noexcept
{
    const int number = 69 + static_cast<int>(std::lround(12.0f * std::log2(hz / 440.0f)));
    return {number, centsFrom(hz, number)};
}
} // namespace rig::dsp
