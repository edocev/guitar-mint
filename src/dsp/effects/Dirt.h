#pragma once

#include "dsp/core/Filter.h"
#include "dsp/core/Oversampler.h"
#include "dsp/effects/Effect.h"

namespace rig::dsp
{
/// Soft clipping of the middle and top with the clean note mixed in, like the classic green pedals.
/// Controls: drive, tone, level (0 to 10).
class Overdrive final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;
    [[nodiscard]] float latency() const noexcept override { return oversampler_.latency(); }

private:
    double rate_ = 48000.0;
    Oversampler oversampler_;
    OnePole body_, tone_, dc_;
    Glide gain_, level_;
};

/// Two hard-driven stages with the middle scooped, thick and long. Controls: fuzz, tone, level (0 to 10).
class Fuzz final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;
    [[nodiscard]] float latency() const noexcept override { return oversampler_.latency(); }

private:
    double rate_ = 48000.0;
    Oversampler oversampler_;
    OnePole input_, between_, smooth_, dc_, dark_, bright_;
    Glide gain_, tone_, level_;
};
} // namespace rig::dsp
