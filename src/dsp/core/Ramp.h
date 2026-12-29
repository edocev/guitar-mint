#pragma once

#include "dsp/core/Realtime.h"

namespace rig::dsp
{
/// A value that glides to its target in a straight line over a fixed time, whatever the block size.
class Ramp
{
public:
    void prepare(double sampleRate, double seconds, float value) noexcept
    {
        steps_ = static_cast<int>(sampleRate * seconds);
        steps_ = steps_ < 1 ? 1 : steps_;
        value_ = target_ = value;
        left_ = 0;
    }
    void setTarget(float target) noexcept RIG_NONBLOCKING
    {
        if (target != target_)
        {
            target_ = target;
            left_ = steps_;
            step_ = (target - value_) / static_cast<float>(steps_);
        }
    }
    void jump(float value) noexcept RIG_NONBLOCKING
    {
        value_ = target_ = value;
        left_ = 0;
    }
    float next() noexcept RIG_NONBLOCKING
    {
        if (left_ > 0)
        {
            value_ = --left_ == 0 ? target_ : value_ + step_;
        }
        return value_;
    }
    [[nodiscard]] float value() const noexcept { return value_; }
    [[nodiscard]] bool moving() const noexcept { return left_ > 0; }

private:
    float value_ = 0.0f, target_ = 0.0f, step_ = 0.0f;
    int steps_ = 1, left_ = 0;
};
} // namespace rig::dsp
