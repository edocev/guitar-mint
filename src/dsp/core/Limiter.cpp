#include "dsp/core/Limiter.h"

#include <algorithm>
#include <cmath>

namespace rig::dsp
{
void Limiter::prepare(double sampleRate) noexcept
{
    recover_ = static_cast<float>(1.0 - std::exp(-1.0 / (0.08 * sampleRate)));
    hold_ = static_cast<int>(0.01 * sampleRate);
    reset();
}

void Limiter::reset() noexcept
{
    gain_ = 1.0f;
    holdLeft_ = 0;
}

void Limiter::process(float& left, float& right) noexcept RIG_NONBLOCKING
{
    // Written so that NaN and Inf end as silence, not as noise.
    left = std::isfinite(left) ? left : 0.0f;
    right = std::isfinite(right) ? right : 0.0f;
    const float peak = std::max(std::fabs(left), std::fabs(right));
    const float needed = peak > ceiling ? ceiling / peak : 1.0f;
    if (needed <= gain_)
    {
        gain_ = needed;
        holdLeft_ = needed < 1.0f ? hold_ : 0;
    }
    else if (holdLeft_ > 0)
    {
        --holdLeft_;
    }
    else
    {
        gain_ = std::min(needed, gain_ + (1.0f - gain_) * recover_);
    }
    left = std::clamp(left * gain_, -ceiling, ceiling);
    right = std::clamp(right * gain_, -ceiling, ceiling);
}
} // namespace rig::dsp
