#pragma once

#include "dsp/core/Realtime.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <vector>

namespace rig::dsp
{
class DelayLine
{
public:
    void prepare(double samples)
    {
        buffer_.assign(std::bit_ceil(static_cast<std::size_t>(std::ceil(samples)) + 8), 0.0f);
        mask_ = buffer_.size() - 1;
        at_ = used_ = 0;
    }
    void reset() noexcept
    {
        // Only what was written since the last time, so a pedal that was never used costs nothing to switch on.
        std::fill_n(buffer_.begin() + 1, std::min(used_, mask_), 0.0f);
        buffer_[0] = 0.0f;
        at_ = used_ = 0;
    }
    void push(float x) noexcept RIG_NONBLOCKING
    {
        at_ = (at_ + 1) & mask_;
        used_ += used_ <= mask_ ? 1 : 0;
        buffer_[at_] = x;
    }
    /// 0 is the newest sample.
    [[nodiscard]] float at(std::size_t samples) const noexcept RIG_NONBLOCKING
    {
        return buffer_[(at_ - samples) & mask_];
    }
    /// Between samples, with a smooth curve through four neighbours. Needs a delay of at least 1.
    [[nodiscard]] float read(float samples) const noexcept RIG_NONBLOCKING
    {
        const float safe = std::clamp(samples, 1.0f, static_cast<float>(mask_ - 3));
        const auto whole = static_cast<std::size_t>(safe);
        const float f = safe - static_cast<float>(whole);
        const float a = at(whole - 1);
        const float b = at(whole);
        const float c = at(whole + 1);
        const float d = at(whole + 2);
        const float c1 = 0.5f * (c - a);
        const float c2 = a - 2.5f * b + 2.0f * c - 0.5f * d;
        const float c3 = 0.5f * (d - a) + 1.5f * (b - c);
        return ((c3 * f + c2) * f + c1) * f + b;
    }

private:
    std::vector<float> buffer_ = std::vector<float>(8, 0.0f);
    std::size_t mask_ = 7, at_ = 0, used_ = 0;
};
} // namespace rig::dsp
