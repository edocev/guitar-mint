#pragma once

#include "dsp/core/Filter.h"

#include <array>
#include <atomic>
#include <optional>
#include <span>

namespace rig::dsp
{
/// Carries the guitar from the audio thread to the tuner, at a quarter or less of the sample rate.
/// One writer, one reader. The reader always gets the newest part.
class PitchTap
{
public:
    static constexpr std::size_t window = 2048;

    void prepare(double sampleRate) noexcept;
    void push(float x) noexcept RIG_NONBLOCKING;

    /// Message thread. Copies the newest samples; false until there are enough, or if they changed meanwhile.
    [[nodiscard]] bool read(std::array<float, window>& to) const noexcept;
    [[nodiscard]] double rate() const noexcept { return rate_.load(std::memory_order_relaxed); }

private:
    static constexpr std::size_t size = window * 2;
    std::array<std::atomic<float>, size> ring_{};
    std::atomic<std::size_t> written_{0};
    std::atomic<double> rate_{12000.0};
    std::array<Biquad, 2> smooth_;
    std::size_t skip_ = 4, at_ = 0;
};

/// Below the lowest string there is only mains hum, and chords seem to have a deep note of their own.
inline constexpr double lowestGuitar = 55.0;
inline constexpr double lowestBass = 25.0;

/// The pitch of one string in Hz, or nothing if there is no clear note. After McLeod's method. Not for the audio
/// thread.
[[nodiscard]] std::optional<float> findPitch(std::span<const float> samples, double rate, double lowest = lowestGuitar);

struct StringTuning
{
    int string = 0;     // 0 is the lowest
    float cents = 0.0f; // above or below
};
inline constexpr std::array<float, 6> standardTuning{82.4069f, 110.0f, 146.8324f, 195.9977f, 246.9417f, 329.6276f};
/// Five strings, the lowest one tuned to A or to B.
inline constexpr std::array<float, 6> bassTuning{27.5f, 30.8677f, 41.2034f, 55.0f, 73.4162f, 97.9989f};

[[nodiscard]] float centsBetween(float hz, float target) noexcept;
[[nodiscard]] StringTuning nearestString(float hz, std::span<const float> tuning = standardTuning) noexcept;
} // namespace rig::dsp
