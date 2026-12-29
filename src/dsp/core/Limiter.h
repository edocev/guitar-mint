#pragma once

#include "dsp/core/Realtime.h"

namespace rig::dsp
{
/// The last protection before the ears. No sample ever leaves above the ceiling, and it adds no delay.
/// Turns down instantly, holds briefly, then recovers slowly. Both sides move together so the image stays put.
class Limiter
{
public:
    static constexpr float ceiling = 0.8912509f; // -1 dBFS

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void process(float& left, float& right) noexcept RIG_NONBLOCKING;
    [[nodiscard]] float gain() const noexcept { return gain_; }

private:
    float gain_ = 1.0f;
    float recover_ = 0.0f;
    int hold_ = 0, holdLeft_ = 0;
};
} // namespace rig::dsp
