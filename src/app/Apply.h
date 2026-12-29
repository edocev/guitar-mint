#pragma once

#include "app/RigModel.h"
#include "engine/Rack.h"

namespace rig::app
{
/// Sends the guitar settings to the audio engine. Safe while it plays.
void apply(const Rig& rig, engine::Rack& rack);
} // namespace rig::app
