#pragma once

#include "dsp/core/Filter.h"
#include "dsp/core/Oversampler.h"
#include "dsp/effects/Effect.h"

#include <array>

namespace rig::dsp
{
/// A modern bass preamp: the clean bass with a compressor, and beside it a distorted copy. Three stages clip like
/// operational amplifiers, and one of two filter paths shapes the result. Our own code. The filters follow a published
/// analysis of such a circuit, see docs/decisions/0007-bass.md.
/// Controls: gain, bass, mid, treble, level, blend, voice, comp (0 to 10), growl, bite (0 or 1).
class BassAmp final : public Effect
{
public:
    static constexpr std::size_t controlCount = 10;

    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;
    [[nodiscard]] float latency() const noexcept override { return oversampler_.latency(); }

private:
    float distort(float x, float first, float body, float drive) noexcept RIG_NONBLOCKING;
    float compress(float x, float threshold, float slope) noexcept RIG_NONBLOCKING;

    double rate_ = 48000.0;
    Oversampler oversampler_;
    OnePole growl_, driveLow_, driveHigh_; // around the clipping stages
    Biquad bite_;
    std::array<Biquad, 4> tight_;
    std::array<Biquad, 3> raw_;
    Biquad notch_, bass_, mid_, treble_;
    OnePole dc_;
    float envelope_ = 0.0f, attack_ = 0.0f, release_ = 0.0f;
    Glide first_, body_, drive_, voice_, clean_, dirty_, threshold_, slope_, level_;
};
} // namespace rig::dsp
