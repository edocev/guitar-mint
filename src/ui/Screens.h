#pragma once

#include "ui/Controls.h"

#include <memory>
#include <optional>

namespace rig::ui
{
class TunerScreen final : public juce::Component
{
public:
    TunerScreen();
    void setCents(std::optional<float> cents); // nothing while no note is heard
    void setString(int index);
    [[nodiscard]] int string() const noexcept { return string_; }
    [[nodiscard]] juce::String verdict() const;
    [[nodiscard]] Key& stringKey(std::size_t i) { return *keys_.at(i); }
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    std::vector<std::unique_ptr<Key>> keys_;
    int string_ = 1;
    std::optional<float> cents_;
    Picture display_, glass_;
};

class SettingsScreen final : public juce::Component
{
public:
    SettingsScreen();
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct Row
    {
        juce::String label;
        std::unique_ptr<DropDown> choice;
    };
    std::vector<Row> rows_;
};
} // namespace rig::ui
