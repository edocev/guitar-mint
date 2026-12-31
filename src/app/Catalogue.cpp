#include "app/Catalogue.h"

#include <cmath>
#include <cstdio>

namespace rig::app
{
namespace
{
constexpr std::array gateControls{ControlSpec{"Threshold", 2.5f}, ControlSpec{"Release", 120, " ms", 5, 500}};
constexpr std::array wahControls{ControlSpec{"Sensitivity", 6}, ControlSpec{"Range", 5.5f}, ControlSpec{"Mix", 8.5f}};
constexpr std::array driveControls{ControlSpec{"Drive", 4}, ControlSpec{"Tone", 6}, ControlSpec{"Level", 7}};
constexpr std::array fuzzControls{ControlSpec{"Fuzz", 6.5f}, ControlSpec{"Tone", 4.5f}, ControlSpec{"Level", 5.5f}};
constexpr std::array chorusControls{ControlSpec{"Rate", 0.7f, " Hz", 0.1f, 6}, ControlSpec{"Depth", 4.5f},
                                    ControlSpec{"Mix", 4}};
constexpr std::array phaserControls{ControlSpec{"Rate", 0.4f, " Hz", 0.1f, 6}, ControlSpec{"Depth", 6}};
constexpr std::array echoControls{ControlSpec{"Time", 380, " ms", 40, 1200}, ControlSpec{"Repeats", 3.5f},
                                  ControlSpec{"Mix", 3}};
constexpr std::array reverbControls{ControlSpec{"Size", 4.5f}, ControlSpec{"Tone", 5}, ControlSpec{"Mix", 2.5f}};

constexpr std::array<EffectSpec, effectCount> effectTable{{
    {EffectId::gate, "Gate", Family::utility, "Silences hum between notes", gateControls},
    {EffectId::wah, "Auto-wah", Family::movement, "Opens up when you pick harder", wahControls},
    {EffectId::drive, "Overdrive", Family::dirt, "Warm grit that follows your picking", driveControls},
    {EffectId::fuzz, "Fuzz", Family::dirt, "Thick, buzzy and loud", fuzzControls},
    {EffectId::chorus, "Chorus", Family::movement, "Shimmery and wide", chorusControls},
    {EffectId::phaser, "Phaser", Family::movement, "A slow, swirling sweep", phaserControls},
    {EffectId::echo, "Echo", Family::space, "Repeats that fade away", echoControls},
    {EffectId::reverb, "Reverb", Family::space, "The size of the room", reverbControls},
}};

constexpr std::array micGain{ControlSpec{"Gain", 24, " dB", 0, 60}};
constexpr std::array micNoise{ControlSpec{"Natural", 50, "%", 0, 100}, ControlSpec{"Strict", 35, "%", 0, 100}};
constexpr std::array micLowCut{ControlSpec{"Below", 90, " Hz", 20, 300}};
constexpr std::array micGate{ControlSpec{"Opens at", -42, " dB", -70, 0}};
constexpr std::array micCompressor{ControlSpec{"Threshold", -18, " dB", -48, 0}, ControlSpec{"Ratio", 3, ":1", 1, 12},
                                   ControlSpec{"Make-up", 4, " dB", 0, 18}};
constexpr std::array micEq{ControlSpec{"Low", 1, " dB", -12, 12}, ControlSpec{"Mid", -2, " dB", -12, 12},
                           ControlSpec{"High", 3, " dB", -12, 12}};
constexpr std::array micDeEsser{ControlSpec{"Amount", 3}};
constexpr std::array micReverb{ControlSpec{"Send", 1}};

constexpr std::array<MicSpec, micCount> micTable{{
    {MicId::gain, "Input", micGain},
    {MicId::noiseFilter, "Noise filter", micNoise},
    {MicId::lowCut, "Low cut", micLowCut},
    {MicId::gate, "Gate", micGate},
    {MicId::compressor, "Compressor", micCompressor},
    {MicId::eq, "EQ", micEq},
    {MicId::deEsser, "De-esser", micDeEsser},
    {MicId::reverb, "Reverb", micReverb},
}};

constexpr std::array<ControlSpec, ampControlCount> ampTable{{{"Gain", 5},
                                                             {"Bass", 5},
                                                             {"Mid", 6},
                                                             {"Treble", 5.5f},
                                                             {"Level", 6},
                                                             {"Blend", 5},
                                                             {"Voice", 3},
                                                             {"Comp", 4},
                                                             {"Growl", 0, {}, 0, 1},
                                                             {"Bite", 0, {}, 0, 1}}};
constexpr std::array<std::size_t, 5> guitarDials{0, 1, 2, 3, 4};
constexpr std::array<std::size_t, 8> bassDials{0, 5, 6, 7, 1, 2, 3, 4};
constexpr std::array<std::size_t, 2> bassSwitches{8, 9};
constexpr std::array ampModels{AmpSpec{"British crunch", AmpLook::british, guitarDials},
                               AmpSpec{"American clean", AmpLook::american, guitarDials},
                               AmpSpec{"Modern high gain", AmpLook::modern, guitarDials},
                               AmpSpec{"Modern bass", AmpLook::bass, bassDials, bassSwitches},
                               AmpSpec{"Your capture", AmpLook::capture, guitarDials}};
constexpr std::array<std::string_view, 4> cabinetTable{"4x12 closed back", "1x12 open back", "4x10 bass",
                                                       "Your cabinet"};
constexpr std::array<std::string_view, presetCount> presetTable{"Clean", "Crunch", "Heavy",
                                                                "Space", "Funk",   "Metal bass"};
} // namespace

std::span<const EffectSpec, effectCount> effects() noexcept
{
    return effectTable;
}
std::span<const MicSpec, micCount> micSections() noexcept
{
    return micTable;
}
std::span<const ControlSpec, ampControlCount> ampControls() noexcept
{
    return ampTable;
}
std::span<const AmpSpec> amps() noexcept
{
    return ampModels;
}
std::span<const std::string_view> cabinets() noexcept
{
    return cabinetTable;
}
std::span<const std::string_view, presetCount> presetNames() noexcept
{
    return presetTable;
}
const EffectSpec& effect(EffectId id) noexcept
{
    return effectTable[static_cast<std::size_t>(id)];
}
const MicSpec& micSection(MicId id) noexcept
{
    return micTable[static_cast<std::size_t>(id)];
}

std::string valueText(const ControlSpec& control, float value)
{
    const int decimals = control.high - control.low <= 11.0f ? 1 : 0;
    const float scale = decimals == 1 ? 10.0f : 1.0f;
    const float rounded = std::round(value * scale) / scale + 0.0f; // + 0 turns "-0" into "0"
    const bool sign = control.unit == " dB" && control.low < 0.0f && rounded > 0.0f;
    std::array<char, 32> text{};
    std::snprintf(text.data(), text.size(), sign ? "+%.*f" : "%.*f", decimals, static_cast<double>(rounded));
    return std::string(text.data()) + std::string(control.unit);
}
} // namespace rig::app
