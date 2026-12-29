#pragma once

#include "dsp/core/Realtime.h"

#include <span>

namespace rig::engine
{
/// What an audio stream plays through. prepare() runs before the audio starts, process() on the audio thread.
class Processor
{
public:
    Processor() = default;
    virtual ~Processor() = default;
    Processor(const Processor&) = delete;
    Processor& operator=(const Processor&) = delete;
    Processor(Processor&&) = delete;
    Processor& operator=(Processor&&) = delete;

    /// Blocks never exceed maxBlock.
    virtual void prepare(double sampleRate, std::size_t maxBlock) = 0;
    /// All three have the same size.
    virtual void process(std::span<const float> input, std::span<float> left, std::span<float> right) noexcept
        RIG_NONBLOCKING = 0;
    /// Fades out so the stream can stop without a click. silent() tells when it is done.
    virtual void setStopping(bool stopping) noexcept = 0;
    [[nodiscard]] virtual bool silent() const noexcept RIG_NONBLOCKING = 0;
};
} // namespace rig::engine
