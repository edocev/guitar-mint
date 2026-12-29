#pragma once

#include "dsp/core/Realtime.h"

#include <span>

namespace rig::dsp
{
/// A recorded amp loaded from a file. Built and warmed up on the message thread for one sample rate.
class Capture
{
public:
    Capture() = default;
    virtual ~Capture() = default;
    Capture(const Capture&) = delete;
    Capture& operator=(const Capture&) = delete;
    Capture(Capture&&) = delete;
    Capture& operator=(Capture&&) = delete;

    /// The only sample rate it is right for.
    [[nodiscard]] virtual double rate() const noexcept RIG_NONBLOCKING = 0;
    /// Works in place on at most `tick` samples.
    virtual void process(std::span<float> samples) noexcept RIG_NONBLOCKING = 0;
};
} // namespace rig::dsp
