#include "dsp/amp/Cabinet.h"

#if defined(__SSE__)
#include <xmmintrin.h>
#endif

namespace rig::dsp
{
namespace
{
/// Sum of products. Compilers may not reorder float additions by themselves, so this is written out for speed.
float dot(const float* a, const float* b, std::size_t count) noexcept
{
    float sum = 0.0f;
    std::size_t i = 0;
#if defined(__SSE__)
    __m128 first = _mm_setzero_ps();
    __m128 second = _mm_setzero_ps();
    for (; i + 8 <= count; i += 8)
    {
        first = _mm_add_ps(first, _mm_mul_ps(_mm_loadu_ps(a + i), _mm_loadu_ps(b + i)));
        second = _mm_add_ps(second, _mm_mul_ps(_mm_loadu_ps(a + i + 4), _mm_loadu_ps(b + i + 4)));
    }
    alignas(16) std::array<float, 4> parts{};
    _mm_store_ps(parts.data(), _mm_add_ps(first, second));
    sum = parts[0] + parts[1] + parts[2] + parts[3];
#endif
    for (; i < count; ++i)
    {
        sum += a[i] * b[i];
    }
    return sum;
}

double sinc(double x) noexcept
{
    return x == 0.0 ? 1.0 : std::sin(std::numbers::pi * x) / (std::numbers::pi * x);
}
} // namespace

Impulse::Impulse(std::span<const float> recording, double recordedRate, double sampleRate) : rate_(sampleRate)
{
    const double step = recordedRate / sampleRate;
    const auto longest = static_cast<std::size_t>(longestSeconds * sampleRate);
    const auto length =
        std::clamp<std::size_t>(static_cast<std::size_t>(static_cast<double>(recording.size()) / step), 1, longest);
    std::vector<float> response(length, 0.0f);
    const double cutoff = std::min(1.0, 1.0 / step);
    const double reach = 24.0 / cutoff;
    double energy = 0.0;
    for (std::size_t n = 0; n < length; ++n)
    {
        const double centre = static_cast<double>(n) * step;
        const auto from = static_cast<std::size_t>(std::max(0.0, std::ceil(centre - reach)));
        const auto to = static_cast<std::size_t>(std::max(0.0, std::floor(centre + reach)));
        double sum = 0.0;
        for (std::size_t k = from; k <= to && k < recording.size(); ++k)
        {
            const double t = static_cast<double>(k) - centre;
            const double window = 0.5 + 0.5 * std::cos(std::numbers::pi * t / (reach + 1.0));
            const double value = std::isfinite(recording[k]) ? static_cast<double>(recording[k]) : 0.0;
            sum += value * sinc(t * cutoff) * window * cutoff;
        }
        const std::size_t left = length - n;
        const std::size_t fade = std::max<std::size_t>(1, length / 8); // no click where the recording is cut
        response[n] = static_cast<float>(sum * std::min(1.0, static_cast<double>(left) / static_cast<double>(fade)));
        energy += static_cast<double>(response[n]) * static_cast<double>(response[n]);
    }
    // Same energy for every recording, independent of the sample rate.
    const double gain = energy > 1e-12 ? 0.9 * std::sqrt(6000.0 / sampleRate) * 2.0 / std::sqrt(energy) : 0.0;
    taps_.assign((length + 7) / 8 * 8, 0.0f);
    for (std::size_t n = 0; n < length; ++n)
    {
        taps_[taps_.size() - 1 - n] = static_cast<float>(static_cast<double>(response[n]) * gain);
    }
    history_.assign(taps_.size() * 2, 0.0f);
}

void Impulse::reset() noexcept RIG_NONBLOCKING
{
    std::ranges::fill(history_, 0.0f);
    at_ = 0;
}

float Impulse::process(float x) noexcept RIG_NONBLOCKING
{
    history_[at_] = history_[at_ + taps_.size()] = x;
    at_ = at_ + 1 == taps_.size() ? 0 : at_ + 1;
    return dot(history_.data() + at_, taps_.data(), taps_.size());
}

void Cabinet::prepare(double sampleRate) noexcept
{
    rate_ = sampleRate;
    setVoice(CabinetVoice::closed4x12);
}

void Cabinet::reset() noexcept RIG_NONBLOCKING
{
    for (Biquad& filter : filters_)
    {
        filter.reset();
    }
}

void Cabinet::setVoice(CabinetVoice voice) noexcept RIG_NONBLOCKING
{
    const Design d(rate_);
    if (voice == CabinetVoice::closed4x12)
    {
        filters_[0].set(d.highPass(78, 0.95f));
        filters_[1].set(d.peak(125, 1.1f, 3.0f));
        filters_[2].set(d.peak(420, 0.9f, -4.0f));
        filters_[3].set(d.peak(2500, 1.3f, 5.5f));
        filters_[4].set(d.peak(3700, 2.5f, -2.5f));
        filters_[5].set(d.lowPass(4900, 0.62f));
        filters_[6].set(d.lowPass(5300, 1.25f));
        trim_ = 1.0f;
    }
    else if (voice == CabinetVoice::open1x12)
    {
        filters_[0].set(d.highPass(95, 0.75f));
        filters_[1].set(d.peak(190, 0.9f, 2.0f));
        filters_[2].set(d.peak(650, 0.8f, -2.5f));
        filters_[3].set(d.peak(3100, 1.2f, 4.5f));
        filters_[4].set(d.peak(1500, 1.5f, 1.0f));
        filters_[5].set(d.lowPass(5000, 0.6f));
        filters_[6].set(d.lowPass(5600, 1.1f));
        trim_ = 1.0f;
    }
    else
    {
        filters_[0].set(d.highPass(34, 0.8f));
        filters_[1].set(d.peak(95, 0.9f, 2.5f));
        filters_[2].set(d.peak(380, 0.8f, -3.0f));
        filters_[3].set(d.peak(2900, 0.9f, 4.0f));
        filters_[4].set(d.peak(1100, 1.2f, -1.0f));
        filters_[5].set(d.lowPass(5600, 0.6f));
        filters_[6].set(d.lowPass(6200, 1.1f));
        trim_ = 1.0f;
    }
    reset();
}

float Cabinet::process(float x) noexcept RIG_NONBLOCKING
{
    for (Biquad& filter : filters_)
    {
        x = filter.process(x);
    }
    return x * trim_;
}
} // namespace rig::dsp
