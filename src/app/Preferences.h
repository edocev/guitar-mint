#pragma once

#include "app/audio/Session.h"

#include <juce_core/juce_core.h>

namespace rig::app
{
/// What the app remembers between starts, apart from sounds.
struct Preferences
{
    std::string card; // empty: choose for me
    unsigned input = 0;
    unsigned period = 128;
    unsigned rate = 48000;
    float volume = 30.0f;
    std::string capture{}; // the player's own amp and cabinet files
    std::string cabinet{};
    bool startedBefore = false; // the first start is muted
    bool mic = false;           // the channel used last
    float music = 100.0f;       // of other programs, while playing guitar

    [[nodiscard]] static Preferences load(const juce::File& file); // anything missing or odd becomes the default
    [[nodiscard]] bool save(const juce::File& file) const;

    friend bool operator==(const Preferences&, const Preferences&) = default;
};

/// ~/.config/guitar-mint, or the folder in RIG_CONFIG.
[[nodiscard]] juce::File configFolder();
} // namespace rig::app
