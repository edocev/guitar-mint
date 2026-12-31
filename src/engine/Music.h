#pragma once

#include "dsp/core/Ramp.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <span>
#include <vector>

namespace rig::engine
{
/// Sound of other programs on its way to the headphones, next to the guitar. One thread pushes, the audio thread pulls.
/// Their clocks differ a little, so it is played very slightly faster or slower to keep the delay the same.
class Music
{
public:
    /// While neither side runs.
    void prepare(double sampleRate);
    void setVolume(float percent) noexcept; // 100% is unchanged

    /// Left and right in turns. Never waits: what does not fit is dropped.
    void push(std::span<const float> stereo) noexcept;
    /// Silence if there is nothing to play. Call with short blocks, up to 64 samples.
    void pull(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING;

private:
    static constexpr std::size_t frames = 1U << 17U; // enough for the 1-2 s that arrive at once at the start
    static constexpr std::size_t taps = 16, phases = 64;
    static_assert(std::atomic<std::size_t>::is_always_lock_free);

    std::vector<std::array<float, 2>> ring_;
    std::array<std::array<float, taps>, phases + 1> between_{}; // weights for reading between two samples
    std::atomic<std::size_t> write_{0}, read_{0};
    std::atomic<bool> dropped_{false}; // the newest sound did not fit
    std::atomic<float> volume_{1.0f};
    dsp::Ramp level_, gate_;
    double fraction_ = 0.0, average_ = 0.0, rate_ = 48000.0;
    std::size_t wanted_ = 0, fade_ = 0; // samples kept waiting, and the length of a fade
    bool flowing_ = false, closing_ = false;
};
} // namespace rig::engine
