#pragma once

#include "app/Catalogue.h"

#include <functional>
#include <vector>

namespace rig::app
{
using ControlValues = std::array<float, maxControls>;

/// Everything a preset, undo or the audio engine needs to know about the sound.
struct Rig
{
    std::vector<EffectId> before{EffectId::gate, EffectId::wah, EffectId::drive};
    std::vector<EffectId> after{EffectId::chorus, EffectId::echo, EffectId::reverb};
    std::array<bool, effectCount> effectOn{};
    std::array<ControlValues, effectCount> effectValues{};
    bool ampOn = true;
    std::size_t amp = 0;
    std::size_t cabinet = 0;
    std::array<float, ampControlCount> ampValues{};
    std::array<bool, micCount> micOn{};
    std::array<ControlValues, micCount> micValues{};
    std::size_t preset = 1;
    bool edited = false;

    friend bool operator==(const Rig&, const Rig&) = default;
};

enum class Side : std::uint8_t
{
    beforeAmp,
    afterAmp
};

/// The one place the sound settings change. Message thread only. Every change can be undone.
class RigModel
{
public:
    /// A guitar sound: everything but the mic.
    struct Preset
    {
        std::vector<EffectId> before, after;
        std::array<bool, effectCount> on{};
        std::array<ControlValues, effectCount> values{};
        bool ampOn = true;
        std::size_t amp = 0, cabinet = 0;
        std::array<float, ampControlCount> ampValues{};

        friend bool operator==(const Preset&, const Preset&) = default;
    };

    RigModel();

    [[nodiscard]] const Rig& rig() const noexcept { return rig_; }
    [[nodiscard]] bool isOn(EffectId id) const noexcept;
    [[nodiscard]] bool isOn(MicId id) const noexcept;
    [[nodiscard]] float value(EffectId id, std::size_t control) const noexcept;
    [[nodiscard]] float value(MicId id, std::size_t control) const noexcept;
    [[nodiscard]] std::vector<EffectId> available() const; // effects not on the board
    [[nodiscard]] std::vector<EffectId> order() const;     // the whole board, in signal order

    void toggle(EffectId id);
    void toggle(MicId id);
    void toggleAmp();
    void selectAmp(std::size_t index);
    void selectCabinet(std::size_t index);

    /// Changes to one control count as one undo step until endGesture() or a different change.
    void setValue(EffectId id, std::size_t control, float value);
    void setValue(MicId id, std::size_t control, float value);
    void setAmpValue(std::size_t control, float value);
    void endGesture() noexcept { gesture_ = -1; }

    void nudge(EffectId id, int direction); // one place left or right, crossing the amp at the ends
    void place(EffectId id, Side side, std::size_t index);
    void add(EffectId id, Side side);
    void remove(EffectId id);

    void loadPreset(std::size_t index);
    void savePreset();

    [[nodiscard]] const std::array<Preset, presetCount>& presets() const noexcept { return presets_; }
    [[nodiscard]] static Preset soundOf(const Rig& rig);
    static void put(const Preset& preset, Rig& rig);
    /// Takes over saved sounds, with anything impossible put right. Cannot be undone.
    void restore(const Rig& rig, const std::array<Preset, presetCount>& presets);

    [[nodiscard]] bool canUndo() const noexcept { return !past_.empty(); }
    void undo();

    std::function<void()> onChange;

private:
    void checkpoint(int gesture = -1);
    void setControl(float& target, const ControlSpec& spec, float value, int gesture);
    void changed() const;
    void takeOff(EffectId id);

    static std::array<Preset, presetCount> factoryPresets();

    Rig rig_;
    std::array<Preset, presetCount> presets_;
    std::vector<Rig> past_;
    int gesture_ = -1;
};
} // namespace rig::app
