#pragma once

#include "app/Sound.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace rig::ui
{
class MainWindow final : public juce::DocumentWindow
{
public:
    MainWindow(bool demo, app::Sound* sound);
    void closeButtonPressed() override;
};
} // namespace rig::ui
