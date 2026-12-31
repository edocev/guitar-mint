#pragma once

#include "dsp/core/Limiter.h"
#include "dsp/core/Ramp.h"

#include <atomic>
#include <cmath>
#include <span>

namespace rig::engine
{
/// The loudest sample since the last look. Written by the audio thread, read and cleared by the window.
class Peak
{
public:
    void raise(float value) noexcept RIG_NONBLOCKING
    {
        float seen = peak_.load(std::memory_order_relaxed);
        if (value > seen && !peak_.compare_exchange_strong(seen, value, std::memory_order_relaxed) && value > seen)
        {
            peak_.store(value, std::memory_order_relaxed); // the window cleared it in between
        }
    }
    float take() noexcept { return peak_.exchange(0.0f, std::memory_order_relaxed); }

private:
    std::atomic<float> peak_{0.0f};
};

/// The end of both channels: volume, mute, limiter, fade. Nothing reaches the ears without passing here.
class Output
{
public:
    void prepare(double sampleRate) noexcept;
    void setGain(float gain) noexcept { gain_.store(gain, std::memory_order_relaxed); }
    void setMuted(bool muted) noexcept { muted_.store(muted, std::memory_order_relaxed); }
    void setStopping(bool stopping) noexcept { stopping_.store(stopping, std::memory_order_relaxed); }
    [[nodiscard]] bool silent() const noexcept RIG_NONBLOCKING { return silent_.load(std::memory_order_acquire); }
    float takePeak() noexcept { return peak_.take(); }

    void process(std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING
    {
        process(left, right, {}, {});
    }
    /// Adds sound that has its own volume and that muting leaves alone. It is limited and faded out all the same.
    void process(std::span<float> left, std::span<float> right, std::span<const float> addLeft,
                 std::span<const float> addRight) noexcept RIG_NONBLOCKING;

private:
    static_assert(std::atomic<float>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);
    std::atomic<float> gain_{1.0f};
    std::atomic<bool> muted_{true}; // silent until someone decides otherwise
    std::atomic<bool> stopping_{false}, silent_{true};
    Peak peak_;
    dsp::Ramp level_, mute_, gate_;
    dsp::Limiter limiter_;
};
} // namespace rig::engine
