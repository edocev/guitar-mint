#include "dsp/core/Sanitise.h"

#include <cmath>

// Checked here because this file sees the flags it is really compiled with.
#if defined(__FAST_MATH__) || (defined(__FINITE_MATH_ONLY__) && __FINITE_MATH_ONLY__)
#error "Finite-math optimisations remove the NaN/Inf checks that protect the output."
#endif

namespace rig::dsp
{
int removeNonFinite(std::span<float> samples) noexcept RIG_NONBLOCKING
{
    int bad = 0;
    for (float& sample : samples)
    {
        if (!std::isfinite(sample))
        {
            sample = 0.0f;
            ++bad;
        }
    }
    return bad;
}
} // namespace rig::dsp
