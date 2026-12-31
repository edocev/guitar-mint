#pragma once

#include "dsp/core/Pitch.h"
#include "ui/Controls.h"

#include <memory>
#include <optional>

namespace rig::ui
{
/// Names whatever note is played and how far off it is. Nothing to choose, so it fits every instrument and tuning.
class TunerScreen final : public juce::Component
{
public:
    TunerScreen() = default;
    /// The pitch now, or nothing while no note is heard. seconds is the time since the last call.
    void hear(std::optional<float> hz, float seconds);
    [[nodiscard]] juce::String noteName() const; // "F#1", or empty
    [[nodiscard]] juce::String verdict() const;
    void paint(juce::Graphics& g) override;

private:
    std::optional<dsp::Note> note_;
    float sinceNote_ = 0.0f;
    Picture display_, glass_;
};

enum class Setting : std::uint8_t
{
    card,
    input,
    response,
    rate,
    startup
};

class SettingsScreen final : public juce::Component
{
public:
    SettingsScreen();
    /// No choices leaves the row switched off, showing the text given as the only choice.
    void show(Setting setting, const juce::StringArray& choices, int selected);
    void showOff(Setting setting, const juce::String& text);
    void setNote(const juce::String& note);
    [[nodiscard]] DropDown& row(Setting setting) { return *rows_.at(static_cast<std::size_t>(setting)).choice; }

    std::function<void(Setting, int)> onChoose;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct Row
    {
        juce::String label;
        std::unique_ptr<DropDown> choice;
    };
    std::vector<Row> rows_;
    juce::String note_;
};
} // namespace rig::ui
