#pragma once

#include "dsp/core/Filter.h"
#include "dsp/core/Oversampler.h"
#include "dsp/effects/Effect.h"

#include <array>
#include <cstdint>

namespace rig::dsp
{
enum class AmpVoice : std::uint8_t
{
    british,
    american,
    modern
};

/// A modelled valve amp: up to three gain stages, tone controls and a power stage. Voicings are our own, in the style
/// of three amp families, and not copies of a product. Controls: gain, bass, mid, treble, level (0 to 10).
class Amp final : public Effect
{
public:
    void prepare(double sampleRate) override;
    void reset() noexcept RIG_NONBLOCKING override;
    /// Changes at once, so only while nothing is heard.
    void setVoice(AmpVoice voice) noexcept RIG_NONBLOCKING;
    void set(std::span<const float> controls) noexcept RIG_NONBLOCKING override;
    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING override;
    [[nodiscard]] float latency() const noexcept override { return oversampler_.latency(); }

private:
    struct Stage
    {
        OnePole high, low; // coupling before the valve, and the treble it loses after
        float bias = 0.0f, tanhBias = 0.0f;
        float process(float x, float gain) noexcept RIG_NONBLOCKING;
    };
    double rate_ = 48000.0;
    AmpVoice voice_ = AmpVoice::british;
    Oversampler oversampler_;
    std::array<Stage, 3> stages_;
    Biquad bright_, bass_, mid_, treble_, depth_;
    OnePole dc_;
    std::array<Glide, 3> gains_;
    Glide power_, level_;
};
} // namespace rig::dsp
