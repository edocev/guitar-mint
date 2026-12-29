#include "dsp/effects/Space.h"

namespace rig::dsp
{
void Echo::prepare(double sampleRate)
{
    rate_ = sampleRate;
    for (std::size_t s = 0; s < 2; ++s)
    {
        lines_[s].prepare(sampleRate * 1.25);
        dark_[s].setHz(sampleRate, 3200.0f);
        thin_[s].setHz(sampleRate, 110.0f);
    }
    time_.setSeconds(sampleRate, 0.12f);
    reset();
}

void Echo::reset() noexcept RIG_NONBLOCKING
{
    for (std::size_t s = 0; s < 2; ++s)
    {
        lines_[s].reset();
        dark_[s].reset();
        thin_[s].reset();
    }
    time_.reset(target_);
    fresh_ = true;
    repeats_.reset();
    mix_.reset();
}

void Echo::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    target_ = std::clamp(controls[0], 40.0f, 1200.0f) * 0.001f * static_cast<float>(rate_);
    if (fresh_)
    {
        time_.reset(target_);
        fresh_ = false;
    }
    repeats_.set(std::clamp(controls[1], 0.0f, 10.0f) * 0.092f); // 92% at most, so it always ends
    mix_.set(controls[2] / 10.0f);
}

void Echo::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float time = time_.low(target_);
        const float repeats = repeats_.next();
        const float mix = mix_.next();
        const float first = lines_[0].read(time);
        const float second = lines_[1].read(time);
        lines_[0].push(0.5f * (left[i] + right[i]) + repeats * thin_[1].high(dark_[1].low(second)));
        lines_[1].push(repeats * thin_[0].high(dark_[0].low(first)) + 0.0f);
        left[i] += mix * (0.85f * first + 0.25f * second);
        right[i] += mix * (0.35f * first + 0.85f * second);
    }
}

void Reverb::prepare(double sampleRate)
{
    rate_ = sampleRate;
    constexpr std::array<double, count> milliseconds{29.71, 36.37, 41.13, 44.93, 50.51, 57.71, 63.29, 71.93};
    for (std::size_t n = 0; n < count; ++n)
    {
        lengths_[n] = static_cast<std::size_t>(milliseconds[n] * 0.001 * sampleRate);
        lines_[n].prepare(static_cast<double>(lengths_[n]));
    }
    constexpr std::array<std::array<double, 3>, 2> spread{{{4.77, 7.13, 11.29}, {5.33, 7.91, 10.37}}};
    for (std::size_t s = 0; s < 2; ++s)
    {
        for (std::size_t n = 0; n < 3; ++n)
        {
            diffusers_[s][n].length = static_cast<std::size_t>(spread[s][n] * 0.001 * sampleRate);
            diffusers_[s][n].line.prepare(static_cast<double>(diffusers_[s][n].length));
        }
        thin_[s].setHz(sampleRate, 160.0f);
    }
    reset();
}

void Reverb::reset() noexcept RIG_NONBLOCKING
{
    for (std::size_t n = 0; n < count; ++n)
    {
        lines_[n].reset();
        decay_[n].reset();
        dark_[n].reset();
    }
    for (std::size_t s = 0; s < 2; ++s)
    {
        thin_[s].reset();
        for (Diffuser& diffuser : diffusers_[s])
        {
            diffuser.line.reset();
        }
    }
    dry_.reset();
    wet_.reset();
}

void Reverb::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    const float seconds = 0.35f * std::pow(18.0f, controls[0] / 10.0f); // until 60 dB quieter: 0.35 to 6.3 s
    const float hz = 1400.0f * std::pow(9.0f, controls[1] / 10.0f);
    for (std::size_t n = 0; n < count; ++n)
    {
        decay_[n].set(std::pow(10.0f, -3.0f * static_cast<float>(lengths_[n]) / (seconds * static_cast<float>(rate_))));
        dark_[n].setHz(rate_, hz);
    }
    const float mix = controls[2] / 10.0f;
    dry_.set(std::min(1.0f, 2.0f - 2.0f * mix));
    // Longer rooms collect more energy, so they are turned down to sit at the same level.
    wet_.set(std::min(1.0f, 2.0f * mix) * 0.42f / std::sqrt(0.4f + seconds));
}

void Reverb::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        std::array<float, 2> in{thin_[0].high(left[i]), thin_[1].high(right[i])};
        for (std::size_t s = 0; s < 2; ++s)
        {
            for (Diffuser& diffuser : diffusers_[s])
            {
                in[s] = diffuser.process(in[s]);
            }
        }
        std::array<float, count> out{};
        float sum = 0.0f;
        for (std::size_t n = 0; n < count; ++n)
        {
            out[n] = dark_[n].low(lines_[n].at(lengths_[n] - 1)) * decay_[n].next();
            sum += out[n];
        }
        float l = 0.0f;
        float r = 0.0f;
        for (std::size_t n = 0; n < count; ++n) // every line feeds every other, without gaining energy
        {
            lines_[n].push(in[n % 2] + out[n] - sum * (2.0f / static_cast<float>(count)));
            (n % 2 == 0 ? l : r) += (n % 4 < 2 ? out[n] : -out[n]);
        }
        const float dry = dry_.next();
        const float wet = wet_.next();
        left[i] = left[i] * dry + l * wet;
        right[i] = right[i] * dry + r * wet;
    }
}
} // namespace rig::dsp
