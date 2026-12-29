#pragma once

#include "dsp/core/DelayLine.h"
#include "dsp/core/Filter.h"
#include "dsp/effects/Effect.h"

#include <array>

namespace rig::dsp
{
/// Repeats that swap sides and get darker. Turning the time bends the pitch, like tape.
/// Controls: time (ms), repeats, mix (0 to 10).
class Echo final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    double rate_ = 48000.0;
    float target_ = 0.0f;
    bool fresh_ = true;
    OnePole time_;
    std::array<DelayLine, 2> lines_;
    std::array<OnePole, 2> dark_, thin_;
    Glide repeats_, mix_;
};

/// Eight crossed delay lines that turn a note into a room. Controls: size, tone, mix (0 to 10).
class Reverb final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    static constexpr std::size_t count = 8;
    struct Diffuser
    {
        DelayLine line;
        std::size_t length = 1;
        float process(float x) noexcept RIG_NONBLOCKING
        {
            const float delayed = line.at(length - 1);
            const float v = x - 0.62f * delayed;
            line.push(v);
            return delayed + 0.62f * v;
        }
    };
    double rate_ = 48000.0;
    std::array<DelayLine, count> lines_;
    std::array<std::size_t, count> lengths_{};
    std::array<Glide, count> decay_;
    std::array<OnePole, count> dark_;
    std::array<std::array<Diffuser, 3>, 2> diffusers_;
    std::array<OnePole, 2> thin_;
    Glide dry_, wet_;
};
} // namespace rig::dsp
