#include "dsp/effects/Movement.h"

namespace rig::dsp
{
void AutoWah::prepare(double sampleRate)
{
    rate_ = sampleRate;
    rise_ = 1.0f - std::exp(-1.0f / (0.004f * static_cast<float>(sampleRate)));
    fall_ = 1.0f - std::exp(-1.0f / (0.12f * static_cast<float>(sampleRate)));
    reset();
}

void AutoWah::reset() noexcept RIG_NONBLOCKING
{
    envelope_ = low_ = band_ = 0.0f;
    cutoff_.reset();
    mix_.reset();
}

void AutoWah::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    sensitivity_ = 1.5f * std::pow(16.0f, controls[0] / 10.0f);
    octaves_ = 0.8f + controls[1] * 0.27f;
    mix_.set(controls[2] / 10.0f);
}

void AutoWah::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    constexpr float damping = 0.3f; // 1/Q
    const float open = std::min(1.0f, envelope_ * sensitivity_);
    const float hz = std::min(320.0f * std::exp2(octaves_ * open), static_cast<float>(rate_) * 0.4f);
    cutoff_.set(std::tan(std::numbers::pi_v<float> * hz / static_cast<float>(rate_)));
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float x = 0.5f * (left[i] + right[i]);
        const float level = std::fabs(x);
        envelope_ += (level - envelope_) * (level > envelope_ ? rise_ : fall_);
        // State variable filter with zero-delay feedback: stable while the cutoff moves.
        const float g = cutoff_.next();
        const float high = (x - low_ - (damping + g) * band_) / (1.0f + g * (g + damping));
        const float band = g * high + band_;
        band_ = g * high + band;
        const float low = g * band + low_;
        low_ = g * band + low;
        const float wet = band * 0.6f + low * 0.3f;
        const float y = x + (wet - x) * mix_.next();
        left[i] = right[i] = y;
    }
}

void Chorus::prepare(double sampleRate)
{
    rate_ = sampleRate;
    line_.prepare(sampleRate * 0.04);
    lowCut_.setHz(sampleRate, 140.0f);
    reset();
}

void Chorus::reset() noexcept RIG_NONBLOCKING
{
    wave_.reset();
    line_.reset();
    lowCut_.reset();
    delay_[0].reset();
    delay_[1].reset();
    mix_.reset();
}

void Chorus::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    hz_ = controls[0];
    // Faster means a shorter sweep, so the pitch wobble stays musical. 30 cents at most.
    depth_ = std::min(0.0028f, 0.0028f / std::max(hz_, 0.1f)) * controls[1] / 10.0f * static_cast<float>(rate_);
    mix_.set(controls[2] / 10.0f);
}

void Chorus::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    const float phase = wave_.advance(rate_, hz_, left.size());
    const auto rate = static_cast<float>(rate_);
    delay_[0].set(0.011f * rate + depth_ * Wave::at(phase));
    delay_[1].set(0.0145f * rate + depth_ * Wave::at(phase + 0.25f));
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        line_.push(lowCut_.high(0.5f * (left[i] + right[i]))); // the lows stay firm in the middle
        const float mix = mix_.next();
        const float dry = 1.0f - 0.35f * mix;
        left[i] = left[i] * dry + line_.read(delay_[0].next()) * mix * 0.85f;
        right[i] = right[i] * dry + line_.read(delay_[1].next()) * mix * 0.85f;
    }
}

void Phaser::prepare(double sampleRate)
{
    rate_ = sampleRate;
    reset();
}

void Phaser::reset() noexcept RIG_NONBLOCKING
{
    wave_.reset();
    for (Side& side : sides_)
    {
        side.state.fill(0.0f);
        side.feedback = 0.0f;
        side.coefficient.reset();
    }
    wet_.reset();
}

void Phaser::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    hz_ = controls[0];
    depth_ = controls[1] / 10.0f;
    wet_.set(std::min(1.0f, depth_ * 2.0f));
}

void Phaser::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    const float phase = wave_.advance(rate_, hz_, left.size());
    for (std::size_t s = 0; s < 2; ++s)
    {
        const float sweep = Wave::at(phase + 0.12f * static_cast<float>(s));
        const float hz = 620.0f * std::exp2(sweep * (0.6f + 1.2f * depth_));
        const float t = std::tan(std::numbers::pi_v<float> * hz / static_cast<float>(rate_));
        sides_[s].coefficient.set((t - 1.0f) / (t + 1.0f));
    }
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float wet = wet_.next();
        for (std::size_t s = 0; s < 2; ++s)
        {
            float& sample = s == 0 ? left[i] : right[i];
            Side& side = sides_[s];
            const float a = side.coefficient.next();
            float y = sample + side.feedback * 0.45f * depth_;
            for (float& z : side.state)
            {
                const float v = y - a * z;
                y = a * v + z;
                z = v;
            }
            side.feedback = y;
            sample = sample * (1.0f - 0.45f * wet) + y * 0.55f * wet;
        }
    }
}
} // namespace rig::dsp
