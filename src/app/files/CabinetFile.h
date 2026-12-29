#pragma once

#include "dsp/amp/Cabinet.h"

#include <juce_core/juce_core.h>
#include <memory>

namespace rig::app
{
struct LoadedCabinet
{
    std::unique_ptr<dsp::Impulse> impulse; // null if it did not work
    juce::String problem;                  // then this says why, for the player
};

/// Reads a speaker recording ("impulse response") from a WAV, AIFF or FLAC file. Uses the first channel.
[[nodiscard]] LoadedCabinet loadCabinet(const juce::File& file, double sampleRate);
} // namespace rig::app
