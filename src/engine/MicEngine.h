#pragma once

#include "engine/Output.h"
#include "engine/Processor.h"
#include "engine/Slot.h"

#include <cstdint>

namespace rig::engine
{
enum class MicPart : std::uint8_t // in signal order, the same as the app's catalogue
{
    gain,
    noiseFilter,
    lowCut,
    gate,
    compressor,
    equaliser,
    deEsser,
    reverb
};
inline constexpr std::size_t micPartCount = 8;

/// The mic for calls. Works in whole ticks, so the block size must be a multiple of dsp::tick.
class MicEngine final : public Processor
{
public:
    MicEngine();

    void prepare(double sampleRate, std::size_t maxBlock) override;
    void set(MicPart part, bool on) noexcept { slots_[static_cast<std::size_t>(part)].setOn(on); }
    void set(MicPart part, std::size_t control, float value) noexcept
    {
        slots_[static_cast<std::size_t>(part)].set(control, value);
    }
    void setMuted(bool muted) noexcept { output_.setMuted(muted); }
    void setStopping(bool stopping) noexcept override { output_.setStopping(stopping); }
    [[nodiscard]] bool silent() const noexcept RIG_NONBLOCKING override { return output_.silent(); }
    float takeInputPeak() noexcept { return input_.take(); }
    float takeOutputPeak() noexcept { return output_.takePeak(); }

    void process(std::span<const float> input, std::span<float> left, std::span<float> right) noexcept
        RIG_NONBLOCKING override;

private:
    std::array<Slot, micPartCount> slots_;
    Peak input_;
    Output output_;
};
} // namespace rig::engine
