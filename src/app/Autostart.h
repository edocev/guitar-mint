#pragma once

#include <juce_core/juce_core.h>

namespace rig::app
{
/// Starting with the desktop: a small file in the folder every Linux desktop reads.
class Autostart
{
public:
    explicit Autostart(juce::File file = standardFile()) : file_(std::move(file)) {}
    [[nodiscard]] bool on() const { return file_.existsAsFile(); }
    [[nodiscard]] bool set(bool on, const juce::File& program) const; // false if the disk refuses
    [[nodiscard]] static juce::File standardFile();

private:
    juce::File file_;
};
} // namespace rig::app
