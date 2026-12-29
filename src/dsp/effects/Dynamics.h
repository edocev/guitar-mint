#pragma once

#include "dsp/core/Filter.h"
#include "dsp/effects/Effect.h"

namespace rig::dsp
{
/// Opens within a millisecond, holds through the decay of a note, then closes at the chosen speed.
/// It opens 6 dB above the level at which it closes, so it does not chatter.
class NoiseGate
{
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void set(float thresholdDb, float releaseMs) noexcept RIG_NONBLOCKING;
    /// The gain for this sample. level is the loudest channel.
    float next(float level) noexcept RIG_NONBLOCKING;

private:
    float rate_ = 48000.0f, fall_ = 0.0f, attack_ = 0.0f, release_ = 0.0f;
    float open_ = 0.0f, close_ = 0.0f, envelope_ = 0.0f, gain_ = 0.0f;
    int hold_ = 0, held_ = 0;
    bool isOpen_ = false;
};

/// Controls: threshold (0 to 10), release (ms).
class Gate final : public Effect
{
public:
    void prepare(double sampleRate) override { gate_.prepare(sampleRate); }
    void reset() noexcept RIG_NONBLOCKING override { gate_.reset(); }
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;

private:
    NoiseGate gate_;
};
} // namespace rig::dsp
