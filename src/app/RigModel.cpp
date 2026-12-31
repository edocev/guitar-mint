#include "app/RigModel.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace rig::app
{
namespace
{
constexpr std::size_t maxUndo = 100;

constexpr std::size_t index(EffectId id) noexcept
{
    return static_cast<std::size_t>(id);
}
constexpr std::size_t index(MicId id) noexcept
{
    return static_cast<std::size_t>(id);
}

template <std::size_t N, typename Specs> std::array<ControlValues, N> defaults(const Specs& specs)
{
    std::array<ControlValues, N> values{};
    for (std::size_t i = 0; i < N; ++i)
    {
        for (std::size_t c = 0; c < specs[i].controls.size(); ++c)
        {
            values[i][c] = specs[i].controls[c].initial;
        }
    }
    return values;
}
} // namespace

std::array<RigModel::Preset, presetCount> RigModel::factoryPresets()
{
    using enum EffectId;
    Preset base;
    base.before = {gate, wah, drive};
    base.after = {chorus, echo, reverb};
    base.values = defaults<effectCount>(effects());
    const auto make = [&base](std::initializer_list<EffectId> on, std::size_t amp, std::size_t cabinet,
                              std::initializer_list<float> ampValues, // the rest start as usual
                              std::initializer_list<std::pair<EffectId, ControlValues>> values)
    {
        Preset preset = base;
        for (const EffectId id : on)
        {
            preset.on[index(id)] = true;
        }
        for (const auto& [id, v] : values)
        {
            preset.values[index(id)] = v;
        }
        preset.amp = amp;
        preset.cabinet = cabinet;
        for (std::size_t c = 0; c < ampControlCount; ++c)
        {
            preset.ampValues[c] = ampControls()[c].initial;
        }
        std::ranges::copy(ampValues, preset.ampValues.begin());
        return preset;
    };
    return {{
        make({gate, chorus, reverb}, 1, 1, {2, 5, 5, 6.5f, 7}, {{chorus, {0.5f, 3, 2.5f}}, {reverb, {4, 6, 3}}}),
        make({gate, drive, reverb}, 0, 0, {5, 5, 6, 5.5f, 6}, {{drive, {4, 6, 7}}, {reverb, {4.5f, 5, 2.5f}}}),
        make({gate, drive}, 2, 0, {8.5f, 6.5f, 3.5f, 6.5f, 6.5f}, {{drive, {2, 6.5f, 9}}, {gate, {5.5f, 60}}}),
        make({gate, chorus, echo, reverb}, 1, 1, {2.5f, 4.5f, 5, 6, 7},
             {{chorus, {0.3f, 6, 5}}, {echo, {620, 6, 5.5f}}, {reverb, {9, 4, 6.5f}}}),
        make({gate, wah, reverb}, 1, 1, {3, 4, 6.5f, 7, 6.5f}, {{wah, {7.5f, 7, 9}}, {reverb, {2, 6, 1.5f}}}),
        make({gate}, 3, 2, {3, 6, 4.5f, 6, 6, 5, 3, 5, 0, 1}, {{gate, {1.5f, 200}}}),
    }};
}

RigModel::RigModel() : presets_(factoryPresets())
{
    rig_.micValues = defaults<micCount>(micSections());
    for (const MicId id : {MicId::gain, MicId::noiseFilter, MicId::lowCut, MicId::compressor, MicId::eq})
    {
        rig_.micOn[index(id)] = true;
    }
    loadPreset(1);
    past_.clear();
}

bool RigModel::isOn(EffectId id) const noexcept
{
    return rig_.effectOn[index(id)];
}
bool RigModel::isOn(MicId id) const noexcept
{
    return rig_.micOn[index(id)];
}
float RigModel::value(EffectId id, std::size_t control) const noexcept
{
    return rig_.effectValues[index(id)][control];
}
float RigModel::value(MicId id, std::size_t control) const noexcept
{
    return rig_.micValues[index(id)][control];
}

std::vector<EffectId> RigModel::order() const
{
    std::vector<EffectId> all = rig_.before;
    all.insert(all.end(), rig_.after.begin(), rig_.after.end());
    return all;
}

std::vector<EffectId> RigModel::available() const
{
    const std::vector<EffectId> used = order();
    std::vector<EffectId> free;
    for (const EffectSpec& spec : effects())
    {
        if (std::ranges::find(used, spec.id) == used.end())
        {
            free.push_back(spec.id);
        }
    }
    return free;
}

void RigModel::toggle(EffectId id)
{
    checkpoint();
    rig_.effectOn[index(id)] = !isOn(id);
    changed();
}

void RigModel::toggle(MicId id)
{
    if (id == MicId::gain) // the input itself has no switch
    {
        return;
    }
    const bool edited = rig_.edited;
    checkpoint();
    rig_.edited = edited; // presets hold the guitar sound only
    rig_.micOn[index(id)] = !isOn(id);
    changed();
}

void RigModel::toggleAmp()
{
    checkpoint();
    rig_.ampOn = !rig_.ampOn;
    changed();
}

void RigModel::selectAmp(std::size_t i)
{
    if (i < amps().size() && i != rig_.amp)
    {
        checkpoint();
        rig_.amp = i;
        changed();
    }
}

void RigModel::selectCabinet(std::size_t i)
{
    if (i < cabinets().size() && i != rig_.cabinet)
    {
        checkpoint();
        rig_.cabinet = i;
        changed();
    }
}

void RigModel::setControl(float& target, const ControlSpec& spec, float value, int gesture)
{
    if (!std::isfinite(value))
    {
        return;
    }
    const float next = std::clamp(value, spec.low, spec.high);
    if (next == target)
    {
        return;
    }
    checkpoint(gesture);
    target = next;
}

void RigModel::setValue(EffectId id, std::size_t control, float value)
{
    if (control < effect(id).controls.size())
    {
        setControl(rig_.effectValues[index(id)][control], effect(id).controls[control], value,
                   static_cast<int>(index(id) * maxControls + control));
        changed();
    }
}

void RigModel::setValue(MicId id, std::size_t control, float value)
{
    if (control < micSection(id).controls.size())
    {
        const bool edited = rig_.edited;
        setControl(rig_.micValues[index(id)][control], micSection(id).controls[control], value,
                   static_cast<int>(1000 + index(id) * maxControls + control));
        rig_.edited = edited;
        changed();
    }
}

void RigModel::setAmpValue(std::size_t control, float value)
{
    if (control < ampControlCount)
    {
        setControl(rig_.ampValues[control], ampControls()[control], value, static_cast<int>(2000 + control));
        changed();
    }
}

void RigModel::takeOff(EffectId id)
{
    std::erase(rig_.before, id);
    std::erase(rig_.after, id);
}

void RigModel::place(EffectId id, Side side, std::size_t i)
{
    Rig next = rig_;
    std::erase(next.before, id);
    std::erase(next.after, id);
    auto& row = side == Side::beforeAmp ? next.before : next.after;
    row.insert(row.begin() + static_cast<std::ptrdiff_t>(std::min(i, row.size())), id);
    if (next.before != rig_.before || next.after != rig_.after)
    {
        checkpoint();
        rig_.before = std::move(next.before);
        rig_.after = std::move(next.after);
        changed();
    }
}

void RigModel::nudge(EffectId id, int direction)
{
    const bool inBefore = std::ranges::find(rig_.before, id) != rig_.before.end();
    const auto& row = inBefore ? rig_.before : rig_.after;
    const auto found = std::ranges::find(row, id);
    if (found == row.end() || direction == 0)
    {
        return;
    }
    const auto at = static_cast<std::size_t>(found - row.begin());
    if (direction > 0 && at + 1 == row.size())
    {
        if (inBefore)
        {
            place(id, Side::afterAmp, 0);
        }
    }
    else if (direction < 0 && at == 0)
    {
        if (!inBefore)
        {
            place(id, Side::beforeAmp, rig_.before.size());
        }
    }
    else
    {
        place(id, inBefore ? Side::beforeAmp : Side::afterAmp, direction > 0 ? at + 1 : at - 1);
    }
}

void RigModel::add(EffectId id, Side side)
{
    const std::vector<EffectId> free = available();
    if (std::ranges::find(free, id) == free.end())
    {
        return;
    }
    checkpoint();
    (side == Side::beforeAmp ? rig_.before : rig_.after).push_back(id);
    rig_.effectOn[index(id)] = true;
    changed();
}

void RigModel::remove(EffectId id)
{
    const std::vector<EffectId> used = order();
    if (std::ranges::find(used, id) == used.end())
    {
        return;
    }
    checkpoint();
    takeOff(id);
    changed();
}

void RigModel::loadPreset(std::size_t i)
{
    if (i >= presetCount)
    {
        return;
    }
    checkpoint();
    put(presets_[i], rig_);
    rig_.preset = i;
    rig_.edited = false;
    changed();
}

void RigModel::savePreset()
{
    presets_[rig_.preset] = soundOf(rig_);
    rig_.edited = false;
    endGesture();
    changed();
}

RigModel::Preset RigModel::soundOf(const Rig& rig)
{
    return {rig.before, rig.after, rig.effectOn, rig.effectValues, rig.ampOn, rig.amp, rig.cabinet, rig.ampValues};
}

void RigModel::put(const Preset& preset, Rig& rig)
{
    rig.before = preset.before;
    rig.after = preset.after;
    rig.effectOn = preset.on;
    rig.effectValues = preset.values;
    rig.ampOn = preset.ampOn;
    rig.amp = preset.amp;
    rig.cabinet = preset.cabinet;
    rig.ampValues = preset.ampValues;
}

void RigModel::restore(const Rig& rig, const std::array<Preset, presetCount>& presets)
{
    const auto fit = [](float& value, const ControlSpec& spec)
    { value = std::isfinite(value) ? std::clamp(value, spec.low, spec.high) : spec.initial; };
    const auto fitAll = [&fit](auto& values, const auto& specs)
    {
        for (std::size_t i = 0; i < specs.size(); ++i)
        {
            for (std::size_t c = 0; c < specs[i].controls.size(); ++c)
            {
                fit(values[i][c], specs[i].controls[c]);
            }
        }
    };
    const auto repair = [&](Preset sound)
    {
        std::array<bool, effectCount> seen{};
        for (std::vector<EffectId>* row : {&sound.before, &sound.after}) // every pedal once at most
        {
            std::erase_if(*row, [&seen](EffectId id)
                          { return index(id) >= effectCount || std::exchange(seen[index(id)], true); });
        }
        fitAll(sound.values, effects());
        for (std::size_t c = 0; c < ampControlCount; ++c)
        {
            fit(sound.ampValues[c], ampControls()[c]);
        }
        sound.amp = sound.amp < amps().size() ? sound.amp : 0;
        sound.cabinet = sound.cabinet < cabinets().size() ? sound.cabinet : 0;
        return sound;
    };
    for (std::size_t i = 0; i < presetCount; ++i)
    {
        presets_[i] = repair(presets[i]);
    }
    rig_ = rig;
    put(repair(soundOf(rig)), rig_);
    fitAll(rig_.micValues, micSections());
    rig_.preset = rig.preset < presetCount ? rig.preset : 0;
    past_.clear();
    endGesture();
    changed();
}

void RigModel::undo()
{
    if (past_.empty())
    {
        return;
    }
    rig_ = std::move(past_.back());
    past_.pop_back();
    endGesture();
    changed();
}

void RigModel::checkpoint(int gesture)
{
    if (gesture == -1 || gesture != gesture_)
    {
        past_.push_back(rig_);
        if (past_.size() > maxUndo)
        {
            past_.erase(past_.begin());
        }
    }
    gesture_ = gesture;
    rig_.edited = true;
}

void RigModel::changed() const
{
    if (onChange)
    {
        onChange();
    }
}
} // namespace rig::app
