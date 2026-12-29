#pragma once

#include "dsp/amp/Capture.h"

#include <filesystem>
#include <memory>
#include <string>

namespace rig::app
{
struct LoadedCapture
{
    std::unique_ptr<dsp::Capture> capture; // null if it did not work
    std::string problem;                   // then this says why, for the player
};

/// Reads a Neural Amp Modeler file (.nam). Takes up to a second, so not while drawing.
[[nodiscard]] LoadedCapture loadCapture(const std::filesystem::path& file, double sampleRate);
} // namespace rig::app
