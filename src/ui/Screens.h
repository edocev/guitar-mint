#pragma once

#include "ui/Controls.h"

#include <memory>
#include <optional>
#include <span>

namespace rig::ui
{
class TunerScreen final : public juce::Component
{
public:
    TunerScreen();
    void setCents(std::optional<float> cents); // nothing while no note is heard
    void setString(int index);
    void setBass(bool bass); // a five string bass instead of a guitar
    /// Follows the pitch to the nearest string, unless the player picked one. Clicking it again lets go.
    void hear(std::optional<float> hz, float seconds);
    [[nodiscard]] bool picked() const noexcept { return picked_; }
    [[nodiscard]] int string() const noexcept { return string_; }
    [[nodiscard]] juce::String verdict() const;
    [[nodiscard]] Key& stringKey(std::size_t i) { return *keys_.at(i); }
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    [[nodiscard]] std::span<const float> tuning() const noexcept;

    std::vector<std::unique_ptr<Key>> keys_;
    int string_ = 1;
    bool picked_ = false, bass_ = false;
    float sinceNote_ = 0.0f;
    std::optional<float> cents_;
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
