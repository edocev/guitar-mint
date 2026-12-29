#pragma once

#include "app/RigModel.h"
#include "engine/MicEngine.h"
#include "engine/Rack.h"

namespace rig::app
{
/// Sends the guitar settings to the audio engine. Safe while it plays.
void apply(const Rig& rig, engine::Rack& rack);
/// The same for the mic.
void apply(const Rig& rig, engine::MicEngine& mic);
} // namespace rig::app
