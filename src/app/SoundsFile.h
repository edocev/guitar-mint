#pragma once

#include "app/RigModel.h"

#include <juce_core/juce_core.h>

namespace rig::app
{
/// The presets and the current sound, as readable JSON with names instead of numbers, so that a later version with
/// more effects can still read it.
[[nodiscard]] juce::String soundsToText(const RigModel& model);
/// Takes over what makes sense and leaves the rest at its default. False if it is not such a file at all.
bool soundsFromText(const juce::String& text, RigModel& model);
} // namespace rig::app
