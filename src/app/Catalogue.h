#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

/// What exists: effects, amps, mic processors and factory presets. Plain data, no JUCE.
namespace rig::app
{
struct ControlSpec
{
    std::string_view name;
    float initial = 0.0f;
    std::string_view unit = {}; // controls without a unit read 0 to 10, like an amp
    float low = 0.0f;
    float high = 10.0f;
};

enum class EffectId : std::uint8_t
{
    gate,
    wah,
    drive,
    fuzz,
    chorus,
    phaser,
    echo,
    reverb
};
enum class Family : std::uint8_t
{
    utility,
    movement,
    dirt,
    space
};
enum class MicId : std::uint8_t
{
    gain,
    noiseFilter,
    lowCut,
    gate,
    compressor,
    eq,
    deEsser,
    reverb
};
enum class AmpLook : std::uint8_t
{
    british,
    american,
    modern,
    bass,
    capture
};

inline constexpr std::size_t effectCount = 8;
inline constexpr std::size_t micCount = 8;
inline constexpr std::size_t maxControls = 3;
inline constexpr std::size_t ampControlCount = 10; // of all amps together
inline constexpr std::size_t presetCount = 6;

struct EffectSpec
{
    EffectId id;
    std::string_view name;
    Family family;
    std::string_view hint;
    std::span<const ControlSpec> controls;
};

struct MicSpec
{
    MicId id;
    std::string_view name;
    std::span<const ControlSpec> controls;
};

struct AmpSpec
{
    std::string_view name;
    AmpLook look;
    // Which of ampControls() it has, in the order shown. Controls keep their value from one amp to another.
    std::span<const std::size_t> dials;
    std::span<const std::size_t> switches = {}; // 0 or 1
};

[[nodiscard]] std::span<const EffectSpec, effectCount> effects() noexcept;
[[nodiscard]] std::span<const MicSpec, micCount> micSections() noexcept;
[[nodiscard]] std::span<const ControlSpec, ampControlCount> ampControls() noexcept;
[[nodiscard]] std::span<const AmpSpec> amps() noexcept;
[[nodiscard]] std::span<const std::string_view> cabinets() noexcept;
[[nodiscard]] std::span<const std::string_view, presetCount> presetNames() noexcept;

[[nodiscard]] const EffectSpec& effect(EffectId id) noexcept;
[[nodiscard]] const MicSpec& micSection(MicId id) noexcept;

/// "5.0", "380 ms", "+3 dB", "3.0:1"
[[nodiscard]] std::string valueText(const ControlSpec& control, float value);
} // namespace rig::app
