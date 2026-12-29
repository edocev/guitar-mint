#include "dsp/effects/Dirt.h"

namespace rig::dsp
{
namespace
{
constexpr float typicalPeak = 0.12f; // a played note from an interface with sensible gain

/// Slightly uneven, like diodes and valves: adds the second harmonic. Slope 1 around zero.
float soft(float x, float bias, float tanhBias) noexcept
{
    return (std::tanh(x + bias) - tanhBias) / (1.0f - tanhBias * tanhBias);
}
} // namespace

void Overdrive::prepare(double sampleRate)
{
    rate_ = sampleRate;
    oversampler_.prepare(sampleRate);
    body_.setHz(oversampler_.rate(sampleRate), 720.0f);
    dc_.setHz(sampleRate, 12.0f);
    reset();
}

void Overdrive::reset() noexcept RIG_NONBLOCKING
{
    oversampler_.reset();
    body_.reset();
    tone_.reset();
    dc_.reset();
    gain_.reset();
    level_.reset();
}

void Overdrive::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    const float gain = 3.0f * std::pow(60.0f, controls[0] / 10.0f);
    gain_.set(gain);
    tone_.setHz(rate_, 700.0f * std::pow(12.0f, controls[1] / 10.0f));
    // The drive knob changes the dirt, not the loudness: divide by what a typical note comes out as.
    const float loudness = 0.45f * std::tanh(gain * typicalPeak) + typicalPeak;
    level_.set(2.6f * typicalPeak / loudness * std::pow(controls[2] / 7.0f, 2.0f));
}

void Overdrive::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    constexpr float bias = 0.12f;
    const float tanhBias = std::tanh(bias);
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float gain = gain_.next();
        float y = oversampler_.process(0.5f * (left[i] + right[i]), [&](float x) noexcept
                                       { return 0.45f * soft(gain * body_.high(x), bias, tanhBias) + x; });
        y = dc_.high(tone_.low(y)) * level_.next();
        left[i] = right[i] = y;
    }
}

void Fuzz::prepare(double sampleRate)
{
    rate_ = sampleRate;
    oversampler_.prepare(sampleRate);
    const double fast = oversampler_.rate(sampleRate);
    input_.setHz(fast, 70.0f);
    between_.setHz(fast, 90.0f);
    smooth_.setHz(fast, 4500.0f);
    dc_.setHz(sampleRate, 12.0f);
    dark_.setHz(sampleRate, 450.0f);
    bright_.setHz(sampleRate, 1100.0f);
    reset();
}

void Fuzz::reset() noexcept RIG_NONBLOCKING
{
    oversampler_.reset();
    for (OnePole* filter : {&input_, &between_, &smooth_, &dc_, &dark_, &bright_})
    {
        filter->reset();
    }
    gain_.reset();
    tone_.reset();
    level_.reset();
}

void Fuzz::set(std::span<const float> controls) noexcept RIG_NONBLOCKING
{
    gain_.set(6.0f * std::pow(80.0f, controls[0] / 10.0f));
    tone_.set(controls[1] / 10.0f);
    level_.set(0.34f * std::pow(controls[2] / 5.5f, 2.0f));
}

void Fuzz::process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
{
    constexpr float bias = 0.25f;
    const float tanhBias = std::tanh(bias);
    for (std::size_t i = 0; i < left.size(); ++i)
    {
        const float gain = gain_.next();
        const float y = oversampler_.process(0.5f * (left[i] + right[i]),
                                             [&](float x) noexcept
                                             {
                                                 const float first = soft(gain * input_.high(x), bias, tanhBias);
                                                 return std::tanh(3.0f * between_.high(smooth_.low(first)));
                                             });
        const float tone = tone_.next();
        const float out = dc_.high(dark_.low(y) * (1.0f - tone) * 1.6f + bright_.high(y) * tone * 1.3f) * level_.next();
        left[i] = right[i] = out;
    }
}
} // namespace rig::dsp
