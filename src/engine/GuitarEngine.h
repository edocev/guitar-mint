#pragma once

#include "dsp/core/Limiter.h"
#include "dsp/core/Ramp.h"

#include <atomic>
#include <cstdint>
#include <span>

namespace rig::engine
{
/// Input -> volume -> limiter -> mute -> output, with meters. Effects slot in before the volume later.
/// prepare() runs before the audio thread starts. The setters and meters are safe from any thread.
class GuitarEngine
{
public:
    void prepare(double sampleRate) noexcept;

    void setVolume(float percent) noexcept; // 0 to 100
    void setMuted(bool muted) noexcept { muted_.store(muted, std::memory_order_relaxed); }
    /// Fades out so the device can stop without a click. silent() tells when it is done.
    void setStopping(bool stopping) noexcept { stopping_.store(stopping, std::memory_order_relaxed); }
    [[nodiscard]] bool silent() const noexcept { return silent_.load(std::memory_order_acquire); }

    /// The loudest sample since the last call.
    float takeInputPeak() noexcept { return inputPeak_.exchange(0.0f, std::memory_order_relaxed); }
    float takeOutputPeak() noexcept { return outputPeak_.exchange(0.0f, std::memory_order_relaxed); }

    /// All three have the same size.
    void process(std::span<const float> input, std::span<float> left, std::span<float> right) noexcept RIG_NONBLOCKING;

    /// 50% is unchanged, 100% is +12 dB, 0% is silence.
    [[nodiscard]] static float volumeGain(float percent) noexcept;

private:
    static_assert(std::atomic<float>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);
    std::atomic<float> volume_{0.36f};
    std::atomic<bool> muted_{true}; // silent until someone decides otherwise
    std::atomic<bool> stopping_{false};
    std::atomic<bool> silent_{true};
    std::atomic<float> inputPeak_{0.0f}, outputPeak_{0.0f};

    dsp::Ramp level_, gate_;
    dsp::Limiter limiter_;
};
} // namespace rig::engine
