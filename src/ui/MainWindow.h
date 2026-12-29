#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace rig::ui
{
class MainWindow final : public juce::DocumentWindow
{
public:
    explicit MainWindow(bool demo);
    void closeButtonPressed() override;
};
} // namespace rig::ui
