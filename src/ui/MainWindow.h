#pragma once

#include "app/Sound.h"

#include <juce_gui_extra/juce_gui_extra.h>
#include <memory>

namespace rig::ui
{
class MainView;

class MainWindow final : public juce::DocumentWindow
{
public:
    MainWindow(bool demo, app::Sound* sound, bool hidden);
    ~MainWindow() override;
    void closeButtonPressed() override; // goes to the panel if there is sound, as a call may need the mic
    bool keyPressed(const juce::KeyPress& key) override;
    void bringBack();
    void askToQuit(); // warns if a call would suddenly hear a mic that is silent here
    [[nodiscard]] MainView& view() noexcept { return *view_; }

private:
    class PanelIcon;
    MainView* view_ = nullptr;
    std::unique_ptr<PanelIcon> icon_;
    juce::ScopedMessageBox question_;
};
} // namespace rig::ui
