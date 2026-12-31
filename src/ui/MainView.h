#pragma once

#include "app/Autostart.h"
#include "app/RigModel.h"
#include "app/Sound.h"
#include "ui/MicDesk.h"
#include "ui/PedalBoard.h"
#include "ui/Screens.h"

namespace rig::ui
{
/// Made-up playing, only for trying the design before there is sound (--demo).
class DemoSignal
{
public:
    [[nodiscard]] Levels next(float seconds, bool guitar);

private:
    juce::Random random_{7};
    float level_ = 0.5f, untilNext_ = 0.0f;
};

/// The whole window at its design size. The window scales it.
class MainView final : public juce::Component, private juce::Timer
{
public:
    static constexpr int designWidth = 1264;
    static constexpr int designHeight = 842;

    enum class Screen : std::uint8_t
    {
        main,
        tuner,
        settings
    };

    /// Without sound the controls still work, for tests and --demo.
    explicit MainView(bool demo, app::Sound* sound = nullptr);
    ~MainView() override;

    void showChannel(engine::Channel channel);
    void showScreen(Screen screen);
    void setMuted(bool muted);
    std::function<void()> onChannel; // after a switch, for the panel icon
    void tick(float seconds);

    [[nodiscard]] engine::Channel channel() const noexcept { return channel_; }
    [[nodiscard]] Screen screen() const noexcept { return screen_; }
    [[nodiscard]] bool muted() const noexcept { return muted_; }
    [[nodiscard]] bool micMuted() const noexcept { return micMuted_; }
    [[nodiscard]] app::RigModel& model() noexcept { return model_; }
    [[nodiscard]] PedalBoard& board() noexcept { return board_; }
    [[nodiscard]] MicDesk& desk() noexcept { return desk_; }
    [[nodiscard]] SettingsScreen& settings() noexcept { return settings_; }
    [[nodiscard]] const juce::String& notice() const noexcept { return notice_; }
    [[nodiscard]] TunerScreen& tuner() noexcept { return tuner_; }
    [[nodiscard]] DropDown& presets() noexcept { return presets_; }
    [[nodiscard]] Key& undoKey() noexcept { return undo_; }
    [[nodiscard]] Key& saveKey() noexcept { return save_; }
    [[nodiscard]] juce::Slider& volume() noexcept { return volume_; }
    [[nodiscard]] juce::Slider& music() noexcept { return music_; }
    [[nodiscard]] Key& muteKey() noexcept { return mute_; }

    void paint(juce::Graphics& g) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;
    bool keyStateChanged(bool down) override;

private:
    class Volume final : public Focusable<juce::Slider>
    {
    public:
        Volume(const juce::String& name, double percent);
        void paint(juce::Graphics& g) override;
    };

    void timerCallback() override;
    void sync(bool animate);
    void refresh();
    void releaseHeldKey();
    void applyMute();
    void choose(Setting setting, int index);
    void openFile(bool capture);
    [[nodiscard]] juce::String fileProblem() const;
    void showStatus(const app::audio::Status& status);
    void setNotice(const juce::String& notice);

    app::Sound* sound_ = nullptr;
    app::RigModel model_;
    engine::Channel channel_ = engine::Channel::guitar;
    Screen screen_ = Screen::main;
    bool muted_ = false, micMuted_ = false, demo_ = false;
    int heldKey_ = 0;
    app::EffectId heldPedal_ = app::EffectId::gate;
    double lastTick_ = 0.0;
    float untilStatus_ = 0.0f, untilPitch_ = 0.0f, tooLoud_ = 0.0f;
    std::unique_ptr<juce::FileChooser> chooser_;
    app::Autostart autostart_;
    juce::String notice_;
    std::vector<std::string> cardNames_;
    DemoSignal signal_;

    Key guitar_{"Guitar", Key::Style::plain, 22.0f}, mic_{"Mic", Key::Style::plain, 22.0f};
    DropDown presets_{"Preset", DropDown::Style::display, 22.0f};
    Key save_{"Save", Key::Style::plain}, undo_{"Undo", Key::Style::plain};
    Key tunerKey_{"Tuner", Key::Style::plain}, settingsKey_{"Settings", Key::Style::plain};
    PedalBoard board_{model_};
    MicDesk desk_{model_};
    TunerScreen tuner_;
    SettingsScreen settings_;
    NeedleMeter in_{"In"}, out_{"Out"};
    Volume volume_{"Volume", 30.0}, music_{"Music", 100.0};
    Key mute_{"Mute", Key::Style::raised, 18.0f};
    juce::TooltipWindow tooltips_{this, 900};
    Picture backdrop_;
};
} // namespace rig::ui
