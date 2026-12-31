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

/// The pitch of one string in Hz, from a low A on a bass up, or nothing if there is no clear note: also for faint mains
/// hum and for chords. After McLeod's method. Not for the audio thread.
[[nodiscard]] std::optional<float> findPitch(std::span<const float> samples, double rate);

/// Any note there is, so that every instrument and every tuning works. Tuned to A = 440 Hz.
struct Note
{
    int number = 69;    // as in MIDI: 69 is that A, and each semitone is one
    float cents = 0.0f; // above or below
};
[[nodiscard]] float centsFrom(float hz, int number) noexcept;
[[nodiscard]] Note nearestNote(float hz) noexcept;
} // namespace rig::dsp
