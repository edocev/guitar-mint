#pragma once

#include "dsp/core/Limiter.h"
#include "dsp/core/Pitch.h"
#include "dsp/core/Ramp.h"
#include "engine/Processor.h"
#include "engine/Rack.h"

#include <atomic>
#include <cstdint>
#include <span>

namespace rig::engine
{
/// Input -> pedalboard -> volume -> limiter -> mute -> output, with meters.
/// prepare() runs before the audio thread starts. The setters and meters are safe from any thread.
class GuitarEngine final : public Processor
{
public:
    void prepare(double sampleRate, std::size_t maxBlock) override;

    [[nodiscard]] Rack& rack() noexcept { return rack_; }
    [[nodiscard]] const dsp::PitchTap& tuner() const noexcept { return tuner_; }
    void setVolume(float percent) noexcept; // 0 to 100
    void setMuted(bool muted) noexcept { muted_.store(muted, std::memory_order_relaxed); }
    void setStopping(bool stopping) noexcept override { stopping_.store(stopping, std::memory_order_relaxed); }
    [[nodiscard]] bool silent() const noexcept RIG_NONBLOCKING override
    {
        return silent_.load(std::memory_order_acquire);
    }

    /// Delay added by the effects, in samples.
    [[nodiscard]] float latency() const noexcept
    {
        return rack_.latency() + (buffered_ ? static_cast<float>(dsp::tick) : 0.0f);
    }
    /// The loudest sample since the last call.
    float takeInputPeak() noexcept { return inputPeak_.exchange(0.0f, std::memory_order_relaxed); }
    float takeOutputPeak() noexcept { return outputPeak_.exchange(0.0f, std::memory_order_relaxed); }

    void process(std::span<const float> input, std::span<float> left, std::span<float> right) noexcept
        RIG_NONBLOCKING override;

    /// 50% is unchanged, 100% is +12 dB, 0% is silence.
    [[nodiscard]] static float volumeGain(float percent) noexcept;

private:
    static_assert(std::atomic<float>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);
    std::atomic<float> volume_{0.36f};
    std::atomic<bool> muted_{true}; // silent until someone decides otherwise
    std::atomic<bool> stopping_{false};
    std::atomic<bool> silent_{true};
    std::atomic<float> inputPeak_{0.0f}, outputPeak_{0.0f};

    Rack rack_;
    dsp::PitchTap tuner_;
    std::array<float, dsp::tick> left_{}, right_{}; // one tick on its way through
    std::size_t at_ = 0;
    bool buffered_ = false; // blocks that are not whole ticks are gathered, which adds one tick of delay
    dsp::Ramp level_, gate_;
    dsp::Limiter limiter_;
};
} // namespace rig::engine
