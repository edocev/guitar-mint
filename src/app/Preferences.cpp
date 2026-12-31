#include "app/Preferences.h"

#include <algorithm>
#include <array>

namespace rig::app
{
namespace
{
template <std::size_t N> unsigned oneOf(const juce::var& value, const std::array<unsigned, N>& allowed, unsigned other)
{
    const auto number = static_cast<unsigned>(static_cast<int>(value));
    return std::ranges::find(allowed, number) != allowed.end() ? number : other;
}
} // namespace

Preferences Preferences::load(const juce::File& file)
{
    const juce::var json = juce::JSON::parse(file.loadFileAsString());
    Preferences p;
    p.card = json["card"].toString().toStdString();
    p.input = static_cast<unsigned>(juce::jlimit(0, 63, static_cast<int>(json["input"])));
    p.period = oneOf(json["period"], std::array{64U, 128U, 256U}, p.period);
    p.rate = oneOf(json["rate"], std::array{44100U, 48000U, 96000U}, p.rate);
    p.volume = juce::jlimit(0.0f, 100.0f, static_cast<float>(json.getProperty("volume", p.volume)));
    p.music = juce::jlimit(0.0f, 100.0f, static_cast<float>(json.getProperty("music", p.music)));
    p.capture = json["capture"].toString().toStdString();
    p.cabinet = json["cabinet"].toString().toStdString();
    p.startedBefore = static_cast<bool>(json["startedBefore"]);
    p.mic = static_cast<bool>(json["mic"]);
    return p;
}

bool Preferences::save(const juce::File& file) const
{
    auto json = std::make_unique<juce::DynamicObject>();
    json->setProperty("card", juce::String::fromUTF8(card.c_str()));
    json->setProperty("input", static_cast<int>(input));
    json->setProperty("period", static_cast<int>(period));
    json->setProperty("rate", static_cast<int>(rate));
    json->setProperty("volume", volume);
    json->setProperty("music", music);
    json->setProperty("capture", juce::String::fromUTF8(capture.c_str()));
    json->setProperty("cabinet", juce::String::fromUTF8(cabinet.c_str()));
    json->setProperty("startedBefore", startedBefore);
    json->setProperty("mic", mic);
    file.getParentDirectory().createDirectory();
    return file.replaceWithText(juce::JSON::toString(juce::var(json.release()))); // through a temporary file
}

juce::File configFolder()
{
    const juce::String chosen = juce::SystemStats::getEnvironmentVariable("RIG_CONFIG", {});
    return chosen.isNotEmpty()
               ? juce::File(chosen)
               : juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("guitar-mint");
}
} // namespace rig::app
