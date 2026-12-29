#include "dsp/effects/Dynamics.h"

namespace rig::dsp
{
void NoiseGate::prepare(double sampleRate) noexcept
{
    rate_ = static_cast<float>(sampleRate);
    fall_ = std::exp(-1.0f / (0.015f * rate_));
    attack_ = 1.0f - std::exp(-1.0f / (0.0005f * rate_));
    hold_ = static_cast<int>(0.05f * rate_);
    set(-60.0f, 100.0f);
    reset();
}

void NoiseGate::reset() noexcept
{
    envelope_ = gain_ = 0.0f;
    held_ = 0;
    isOpen_ = false;
}

void NoiseGate::set(float thresholdDb, float releaseMs) noexcept RIG_NONBLOCKING
{
    open_ = std::pow(10.0f, thresholdDb / 20.0f);
    close_ = open_ * 0.5f;
    release_ = 1.0f - std::exp(-3.0f / (std::max(releaseMs, 1.0f) * 0.001f * rate_)); // 95% closed after the release
}

float NoiseGate::next(float level) noexcept RIG_NONBLOCKING
{
    envelope_ = std::max(level, envelope_ * fall_);
    if (envelope_ >= open_ || (isOpen_ && envelope_ >= close_))
    {
        isOpen_ = true;
        held_ = hold_;
    }
    else if (held_ > 0)
    {
        --held_;
    }
    else
    {
        isOpen_ = false;
    }
    gain_ += ((isOpen_ ? 1.0f : 0.0f) - gain_) * (isOpen_ ? attack_ : release_);
    return gain_;
}

void Gate::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    gate_.set(-80.0f + controls[0] * 6.0f, controls[1]);
}

void Gate::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float gain = gate_.next(std::max(std::fabs(left[i]), std::fabs(right[i])));
        left[i] *= gain;
        right[i] *= gain;
    }
}
} // namespace rig::dsp
