#pragma once

#include "dsp/core/Filter.h"
#include "dsp/effects/Effect.h"

#include <array>
#include <cstdint>
#include <vector>

namespace rig::dsp
{
/// A recorded speaker response, played by direct convolution: no added delay and a steady load.
class Impulse
{
public:
    static constexpr double longestSeconds = 0.0427; // 2048 samples at 48 kHz, enough for a guitar cabinet

    /// Fits the recording to the sample rate, cuts it to length and evens out its loudness.
    Impulse(std::span<const float> recording, double recordedRate, double sampleRate);
    void reset() noexcept RIG_NONBLOCKING;
    [[nodiscard]] float process(float x) noexcept RIG_NONBLOCKING;
    [[nodiscard]] double rate() const noexcept RIG_NONBLOCKING { return rate_; }
    [[nodiscard]] std::size_t size() const noexcept { return taps_.size(); }

private:
    double rate_;
    std::vector<float> taps_;    // newest last
    std::vector<float> history_; // everything twice, so that a full window is always in one piece
    std::size_t at_ = 0;
};

enum class CabinetVoice : std::uint8_t
{
    closed4x12,
    open1x12,
    bass4x10
};

/// The built-in cabinets, made of filters. No recordings, so nothing to license.
class Cabinet
{
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept RIG_NONBLOCKING;
    void setVoice(CabinetVoice voice) noexcept RIG_NONBLOCKING;
    [[nodiscard]] float process(float x) noexcept RIG_NONBLOCKING;

private:
    double rate_ = 48000.0;
    float trim_ = 1.0f;
    std::array<Biquad, 7> filters_;
};
} // namespace rig::dsp
