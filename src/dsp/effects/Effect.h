#pragma once

#include "dsp/core/Realtime.h"

#include <cstddef>
#include <span>

namespace rig::dsp
{
/// Controls are read, and effects run, in steps of this many samples, counted from the start of the stream.
/// So the sound does not depend on the block size.
inline constexpr std::size_t tick = 16;

/// One pedal. Mono pedals take the middle of a stereo signal. Dry/wet fading when switched happens outside.
class Effect
{
public:
    Effect() = default;
    virtual ~Effect() = default;
    Effect(const Effect&) = delete;
    Effect& operator=(const Effect&) = delete;
    Effect(Effect&&) = delete;
    Effect& operator=(Effect&&) = delete;

    virtual void prepare(double sampleRate) = 0;       // may allocate; includes reset()
    virtual void reset() noexcept RIG_NONBLOCKING = 0; // back to the state after prepare()
    /// Control values in the units shown to the player, already smoothed. Called before every process().
    virtual void set(std::span<const float> controls) noexcept RIG_NONBLOCKING = 0;
    /// Works in place on at most `tick` samples.
    virtual void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING = 0;
    [[nodiscard]] virtual float latency() const noexcept { return 0.0f; } // samples
};

/// A gain that moves in a straight line across one tick, so control steps are never heard.
class Glide
{
public:
    void set(float target) noexcept RIG_NONBLOCKING
    {
        value_ = fresh_ ? target : end_;
        end_ = target;
        step_ = (end_ - value_) / static_cast<float>(tick);
        fresh_ = false;
    }
    void reset() noexcept { fresh_ = true; }
    float next() noexcept RIG_NONBLOCKING { return value_ += step_; }

private:
    float value_ = 0.0f, end_ = 0.0f, step_ = 0.0f;
    bool fresh_ = true;
};
} // namespace rig::dsp
