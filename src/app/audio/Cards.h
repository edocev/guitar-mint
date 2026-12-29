#pragma once

#include <string>
#include <vector>

namespace rig::app::audio
{
/// A sound card that can record and play at the same time.
struct Card
{
    int number = 0;   // changes between plug-ins, so settings remember the name
    std::string name; // "MiniFuse 1"
    std::string pcm;  // "hw:1,0"
    bool usb = false;

    friend bool operator==(const Card&, const Card&) = default;
};

[[nodiscard]] std::vector<Card> findCards();

/// The remembered card if it is there. With nothing remembered, a USB interface before built-in sound.
[[nodiscard]] const Card* chooseCard(const std::vector<Card>& cards, const std::string& remembered);
} // namespace rig::app::audio
