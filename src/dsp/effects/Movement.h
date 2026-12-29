#pragma once

#include "dsp/core/DelayLine.h"
#include "dsp/core/Filter.h"
#include "dsp/effects/Effect.h"

#include <array>

namespace rig::dsp
{
/// A slow sine, 0 to 1 in phase.
class Wave
{
public:
    void reset() noexcept { phase_ = 0.0f; }
    /// Moves on by one tick and returns the phase.
    float advance(double rate, float hz, std::size_t samples) noexcept RIG_NONBLOCKING
    {
        phase_ += hz * static_cast<float>(samples) / static_cast<float>(rate);
        phase_ -= std::floor(phase_);
        return phase_;
    }
    [[nodiscard]] static float at(float phase) noexcept { return std::sin(2.0f * std::numbers::pi_v<float> * phase); }

private:
    float phase_ = 0.0f;
};

/// A resonant filter that opens with the picking. Controls: sensitivity, range, mix (0 to 10).
class AutoWah final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    double rate_ = 48000.0;
    float sensitivity_ = 1.0f, octaves_ = 2.0f, rise_ = 0.0f, fall_ = 0.0f, envelope_ = 0.0f;
    float low_ = 0.0f, band_ = 0.0f;
    Glide cutoff_, mix_;
};

/// Two slightly detuned copies, one on each side. Controls: rate (Hz), depth, mix (0 to 10).
class Chorus final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    double rate_ = 48000.0;
    float hz_ = 0.7f, depth_ = 0.0f;
    Wave wave_;
    DelayLine line_;
    OnePole lowCut_;
    std::array<Glide, 2> delay_;
    Glide mix_;
};

/// Four moving notches. Controls: rate (Hz), depth (0 to 10).
class Phaser final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    struct Side
    {
        std::array<float, 4> state{};
        float feedback = 0.0f;
        Glide coefficient;
    };
    double rate_ = 48000.0;
    float hz_ = 0.4f, depth_ = 0.0f;
    Wave wave_;
    std::array<Side, 2> sides_;
    Glide wet_;
};
} // namespace rig::dsp
