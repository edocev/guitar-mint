#pragma once

#include "dsp/core/Pitch.h"
#include "engine/Music.h"
#include "engine/Output.h"
#include "engine/Processor.h"
#include "engine/Rack.h"

#include <array>
#include <atomic>
#include <span>

namespace rig::engine
{
/// Input -> pedalboard -> volume -> mute, plus the music of other programs -> limiter -> output, with meters.
/// prepare() runs before the audio thread starts. Everything else but process() is safe from any thread.
class GuitarEngine final : public Processor
{
public:
    void prepare(double sampleRate, std::size_t maxBlock) override;

    [[nodiscard]] Rack& rack() noexcept { return rack_; }
    [[nodiscard]] const dsp::PitchTap& tuner() const noexcept { return tuner_; }
    /// Has its own prepare(), as it starts before the guitar does.
    [[nodiscard]] Music& music() noexcept { return music_; }
    void setVolume(float percent) noexcept { output_.setGain(volumeGain(percent)); }
    void setMuted(bool muted) noexcept { output_.setMuted(muted); }
    void setStopping(bool stopping) noexcept override { output_.setStopping(stopping); }
    [[nodiscard]] bool silent() const noexcept RIG_NONBLOCKING override { return output_.silent(); }

    /// Delay added by the effects, in samples.
    [[nodiscard]] float latency() const noexcept
    {
        return rack_.latency() + (buffered_.load(std::memory_order_relaxed) ? static_cast<float>(dsp::tick) : 0.0f);
    }
    float takeInputPeak() noexcept { return input_.take(); }
    float takeOutputPeak() noexcept { return output_.takePeak(); }

    void process(std::span<const float> input, std::span<float> left, std::span<float> right) noexcept
        RIG_NONBLOCKING override;

    /// 50% is unchanged, 100% is +12 dB, 0% is silence.
    [[nodiscard]] static float volumeGain(float percent) noexcept;

private:
    Peak input_;
    Rack rack_;
    dsp::PitchTap tuner_;
    Music music_;
    Output output_;
    std::array<float, dsp::tick> left_{}, right_{}; // one tick on its way through
    std::size_t at_ = 0;
    std::atomic<bool> buffered_{false}; // blocks that are not whole ticks are gathered: one tick of delay
};
} // namespace rig::engine
