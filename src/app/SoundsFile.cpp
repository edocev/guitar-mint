#include "app/SoundsFile.h"

#include <memory>

namespace rig::app
{
namespace
{
juce::String name(std::string_view text)
{
    return juce::String::fromUTF8(text.data(), static_cast<int>(text.size()));
}

using Object = std::unique_ptr<juce::DynamicObject>;

juce::var finish(Object object)
{
    return object.release(); // the var counts references from here on
}

template <typename Specs, typename On, typename Values>
juce::var writeAll(const Specs& specs, const On& on, const Values& values)
{
    auto all = std::make_unique<juce::DynamicObject>();
    for (std::size_t i = 0; i < specs.size(); ++i)
    {
        auto one = std::make_unique<juce::DynamicObject>();
        one->setProperty("on", on[i]);
        for (std::size_t c = 0; c < specs[i].controls.size(); ++c)
        {
            one->setProperty(name(specs[i].controls[c].name), values[i][c]);
        }
        all->setProperty(name(specs[i].name), finish(std::move(one)));
    }
    return finish(std::move(all));
}

template <typename Specs, typename On, typename Values>
void readAll(const juce::var& all, const Specs& specs, On& on, Values& values)
{
    for (std::size_t i = 0; i < specs.size(); ++i)
    {
        const juce::var one = all[juce::Identifier(name(specs[i].name))];
        on[i] = static_cast<bool>(one.getProperty("on", on[i]));
        for (std::size_t c = 0; c < specs[i].controls.size(); ++c)
        {
            values[i][c] = static_cast<float>(one.getProperty(name(specs[i].controls[c].name), values[i][c]));
        }
    }
}

template <typename Names, typename Get> juce::var nameAt(const Names& names, std::size_t i, Get get)
{
    return i < names.size() ? name(get(names[i])) : juce::String();
}

template <typename Names, typename Get>
std::size_t find(const Names& names, const juce::var& wanted, std::size_t otherwise, Get get)
{
    for (std::size_t i = 0; i < names.size(); ++i)
    {
        if (name(get(names[i])) == wanted.toString())
        {
            return i;
        }
    }
    return otherwise;
}

constexpr auto ampName = [](const AmpSpec& amp) { return amp.name; };
constexpr auto itself = [](std::string_view text) { return text; };

juce::var write(const RigModel::Preset& p)
{
    auto json = std::make_unique<juce::DynamicObject>();
    const auto row = [](const std::vector<EffectId>& ids)
    {
        juce::Array<juce::var> names;
        for (const EffectId id : ids)
        {
            names.add(name(effect(id).name));
        }
        return juce::var(names);
    };
    json->setProperty("before the amp", row(p.before));
    json->setProperty("after the amp", row(p.after));
    json->setProperty("effects", writeAll(effects(), p.on, p.values));
    auto amp = std::make_unique<juce::DynamicObject>();
    amp->setProperty("on", p.ampOn);
    amp->setProperty("type", nameAt(amps(), p.amp, ampName));
    amp->setProperty("cabinet", nameAt(cabinets(), p.cabinet, itself));
    for (std::size_t c = 0; c < ampControlCount; ++c)
    {
        amp->setProperty(name(ampControls()[c].name), p.ampValues[c]);
    }
    json->setProperty("amp", finish(std::move(amp)));
    return finish(std::move(json));
}

RigModel::Preset read(const juce::var& json, RigModel::Preset p)
{
    if (!json.isObject())
    {
        return p;
    }
    const auto row = [&json](const char* key, std::vector<EffectId>& ids)
    {
        if (const juce::Array<juce::var>* names = json[key].getArray())
        {
            ids.clear();
            for (const juce::var& wanted : *names)
            {
                const std::size_t i = find(effects(), wanted, effectCount, [](const EffectSpec& e) { return e.name; });
                if (i < effectCount)
                {
                    ids.push_back(effects()[i].id);
                }
            }
        }
    };
    row("before the amp", p.before);
    row("after the amp", p.after);
    readAll(json["effects"], effects(), p.on, p.values);
    const juce::var& amp = json["amp"];
    p.ampOn = static_cast<bool>(amp.getProperty("on", p.ampOn));
    p.amp = find(amps(), amp["type"], p.amp, ampName);
    p.cabinet = find(cabinets(), amp["cabinet"], p.cabinet, itself);
    for (std::size_t c = 0; c < ampControlCount; ++c)
    {
        p.ampValues[c] = static_cast<float>(amp.getProperty(name(ampControls()[c].name), p.ampValues[c]));
    }
    return p;
}
} // namespace

juce::String soundsToText(const RigModel& model)
{
    auto json = std::make_unique<juce::DynamicObject>();
    json->setProperty("version", 1);
    const Rig& rig = model.rig();
    json->setProperty("preset", nameAt(presetNames(), rig.preset, itself));
    json->setProperty("edited", rig.edited);
    json->setProperty("now", write(RigModel::soundOf(rig)));
    json->setProperty("mic", writeAll(micSections(), rig.micOn, rig.micValues));
    auto presets = std::make_unique<juce::DynamicObject>();
    for (std::size_t i = 0; i < presetCount; ++i)
    {
        presets->setProperty(name(presetNames()[i]), write(model.presets()[i]));
    }
    json->setProperty("presets", finish(std::move(presets)));
    return juce::JSON::toString(finish(std::move(json)));
}

bool soundsFromText(const juce::String& text, RigModel& model)
{
    const juce::var json = juce::JSON::parse(text);
    if (!json.isObject() || static_cast<int>(json["version"]) != 1)
    {
        return false;
    }
    std::array<RigModel::Preset, presetCount> presets = model.presets();
    for (std::size_t i = 0; i < presetCount; ++i)
    {
        presets[i] = read(json["presets"][juce::Identifier(name(presetNames()[i]))], presets[i]);
    }
    Rig rig = model.rig();
    RigModel::put(read(json["now"], RigModel::soundOf(rig)), rig);
    readAll(json["mic"], micSections(), rig.micOn, rig.micValues);
    rig.preset = find(presetNames(), json["preset"], rig.preset, itself);
    rig.edited = static_cast<bool>(json["edited"]);
    model.restore(rig, presets);
    return true;
}
} // namespace rig::app
