#pragma once

#include "dsp/core/Realtime.h"

#include <span>

namespace rig::dsp
{
/// Replaces NaN and Inf with silence. Returns how many samples were bad.
int removeNonFinite(std::span<float> samples) noexcept RIG_NONBLOCKING;
} // namespace rig::dsp
