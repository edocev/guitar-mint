#include "app/Apply.h"

namespace rig::app
{
static_assert(effectCount == engine::pedalCount && ampControlCount == engine::ampControls);
static_assert(static_cast<int>(EffectId::gate) == static_cast<int>(engine::PedalId::gate) &&
              static_cast<int>(EffectId::drive) == static_cast<int>(engine::PedalId::drive) &&
              static_cast<int>(EffectId::reverb) == static_cast<int>(engine::PedalId::reverb));
static_assert(static_cast<int>(AmpLook::capture) == static_cast<int>(engine::AmpChoice::capture));

void apply(const Rig& rig, engine::Rack& rack)
{
    const auto pedals = [](const std::vector<EffectId>& ids)
    {
        std::vector<engine::PedalId> out;
        out.reserve(ids.size());
        for (const EffectId id : ids)
        {
            out.push_back(static_cast<engine::PedalId>(id));
        }
        return out;
    };
    rack.setOrder(pedals(rig.before), pedals(rig.after));
    for (std::size_t i = 0; i < effectCount; ++i)
    {
        const auto id = static_cast<engine::PedalId>(i);
        rack.setPedal(id, rig.effectOn[i]);
        for (std::size_t c = 0; c < maxControls; ++c)
        {
            rack.setPedal(id, c, rig.effectValues[i][c]);
        }
    }
    rack.setAmp(rig.ampOn, static_cast<engine::AmpChoice>(rig.amp), static_cast<engine::CabinetChoice>(rig.cabinet));
    for (std::size_t c = 0; c < ampControlCount; ++c)
    {
        rack.setAmp(c, rig.ampValues[c]);
    }
}

void apply(const Rig& rig, engine::MicEngine& mic)
{
    static_assert(micCount == engine::micPartCount);
    static_assert(static_cast<int>(MicId::noiseFilter) == static_cast<int>(engine::MicPart::noiseFilter) &&
                  static_cast<int>(MicId::reverb) == static_cast<int>(engine::MicPart::reverb));
    for (std::size_t i = 0; i < micCount; ++i)
    {
        const auto part = static_cast<engine::MicPart>(i);
        mic.set(part, rig.micOn[i] || part == engine::MicPart::gain); // the input gain has no switch
        for (std::size_t c = 0; c < maxControls; ++c)
        {
            mic.set(part, c, rig.micValues[i][c]);
        }
    }
}
} // namespace rig::app
