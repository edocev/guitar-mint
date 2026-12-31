#pragma once

#include <NAM/get_dsp.h>

namespace rig::app
{
/// Captures come from strangers, and the library that plays them trusts the sizes a file claims: a false one makes it
/// read or write outside its memory. So this accepts only what the official trainer makes, with every size within
/// bounds and exactly as many numbers as those sizes need. Throws if anything is missing or of the wrong type.
[[nodiscard]] bool isSafeCapture(const nlohmann::json& file);
} // namespace rig::app
