#include "ui/MainView.h"

#include <algorithm>
#include <array>

namespace rig::ui
{
namespace
{
constexpr int contentTop = 92;
constexpr int footerTop = 722;
const juce::Rectangle<int> noticeArea(418, footerTop, 370, 120);
constexpr std::array periods{64U, 128U, 256U};
constexpr std::array rates{44100U, 48000U, 96000U};
} // namespace

Levels DemoSignal::next(float seconds, bool guitar)
{
    untilNext_ -= seconds;
    if (untilNext_ <= 0.0f)
    {
        level_ = 0.5f + random_.nextFloat() * 0.35f;
        untilNext_ = guitar ? 0.42f + random_.nextFloat() * 0.7f : 0.13f + random_.nextFloat() * 0.3f;
    }
    level_ *= std::pow(guitar ? 0.984f : 0.94f, seconds * 60.0f);
    return {level_, level_, true};
}

MainView::Volume::Volume()
{
    setTitle("Volume");
    setSliderStyle(LinearHorizontal);
    setTextBoxStyle(NoTextBox, false, 0, 0);
    setRange(0.0, 100.0, 1.0);
    setValue(30.0, juce::dontSendNotification);
    setTextValueSuffix("%");
    setWantsKeyboardFocus(true);
}

void MainView::Volume::paint(juce::Graphics& g)
{
    const float y = static_cast<float>(getHeight()) / 2.0f;
    g.setColour(juce::Colour(0xff0c0e0e));
    g.fillRoundedRectangle(4.0f, y - 3.5f, static_cast<float>(getWidth()) - 8.0f, 7.0f, 3.5f);
    const juce::Rectangle<float> cap =
        juce::Rectangle<float>(18.0f, 30.0f).withCentre({getPositionOfValue(getValue()), y});
    shadow(g, rounded(cap, 3.0f), 0.5f, 4, 3);
    g.setGradientFill(vertical(cap, {{0.0, juce::Colour(0xfffbfbf7)}, {1.0, juce::Colour(0xffb3b7b0)}}));
    g.fillRoundedRectangle(cap, 3.0f);
    g.setColour(colour::ink);
    g.fillRect(cap.withSizeKeepingCentre(2.0f, 30.0f));
}

MainView::MainView(bool demo, app::Sound* sound) : sound_(sound), demo_(demo)
{
    setOpaque(true);
    setWantsKeyboardFocus(true);
    setFocusContainerType(FocusContainerType::keyboardFocusContainer);

    guitar_.setInk(juce::Colour(0xffb9beb8));
    mic_.setInk(juce::Colour(0xffb9beb8));
    guitar_.onClick = [this] { showChannel(engine::Channel::guitar); };
    mic_.onClick = [this] { showChannel(engine::Channel::mic); };
    for (std::size_t i = 0; i < app::presetCount; ++i)
    {
        presets_.addItem(text(app::presetNames()[i]), static_cast<int>(i) + 1);
    }
    presets_.onChange = [this] { model_.loadPreset(static_cast<std::size_t>(presets_.getSelectedId() - 1)); };
    save_.onClick = [this] { model_.savePreset(); };
    undo_.onClick = [this] { model_.undo(); };
    undo_.setTooltip("Ctrl+Z");
    tunerKey_.setTooltip("T");
    mute_.setTooltip("M");
    tunerKey_.onClick = [this] { showScreen(screen_ == Screen::tuner ? Screen::main : Screen::tuner); };
    settingsKey_.onClick = [this] { showScreen(screen_ == Screen::settings ? Screen::main : Screen::settings); };
    mute_.onClick = [this] { setMuted(!muted_); };
    desk_.onMute = [this] { setMuted(!micMuted_); };
    volume_.onValueChange = [this]
    {
        repaint(volume_.getRight(), footerTop, 70, 120);
        if (sound_ != nullptr)
        {
            sound_->setVolume(static_cast<float>(volume_.getValue()));
        }
    };
    settings_.onChoose = [this](Setting setting, int index) { choose(setting, index); };

    for (juce::Component* child :
         std::initializer_list<juce::Component*>{&guitar_, &mic_, &presets_, &save_, &undo_, &tunerKey_, &settingsKey_,
                                                 &board_, &desk_, &tuner_, &settings_, &in_, &out_, &volume_, &mute_})
    {
        addAndMakeVisible(*child);
    }
    model_.onChange = [this] { sync(true); };
    setSize(designWidth, designHeight);
    if (sound_ != nullptr)
    {
        volume_.setValue(sound_->preferences().volume, juce::dontSendNotification);
        muted_ = sound_->firstStart();
        sound_->play(channel_);
        showStatus(sound_->status());
    }
    else
    {
        setNotice(demo_ ? "Demo, no sound" : "Sound is off");
    }
    sync(false);
    refresh();
    startTimerHz(60);
}

MainView::~MainView()
{
    stopTimer();
}

void MainView::sync(bool animate)
{
    board_.sync(animate);
    desk_.sync(animate);
    presets_.setSelectedId(static_cast<int>(model_.rig().preset) + 1, juce::dontSendNotification);
    refresh();
}

void MainView::refresh()
{
    const bool guitar = channel_ == engine::Channel::guitar;
    guitar_.setToggleState(guitar, juce::dontSendNotification);
    mic_.setToggleState(!guitar, juce::dontSendNotification);
    tunerKey_.setToggleState(screen_ == Screen::tuner, juce::dontSendNotification);
    settingsKey_.setToggleState(screen_ == Screen::settings, juce::dontSendNotification);
    presets_.setVisible(guitar);
    tunerKey_.setVisible(guitar);
    save_.setVisible(guitar && model_.rig().edited);
    undo_.setVisible(model_.canUndo());
    undo_.setTopLeftPosition(guitar ? (save_.isVisible() ? save_.getRight() : save_.getX()) : 230, undo_.getY());
    board_.setVisible(guitar && screen_ == Screen::main);
    desk_.setVisible(!guitar && screen_ == Screen::main);
    tuner_.setVisible(screen_ == Screen::tuner);
    settings_.setVisible(screen_ == Screen::settings);
    mute_.setVisible(guitar); // the mic has its own, bigger one
    mute_.setToggleState(muted_, juce::dontSendNotification);
    mute_.setButtonText(muted_ ? "Unmute" : "Mute");
    mute_.setTitle(muted_ ? "Unmute" : "Mute");
    desk_.setMuted(micMuted_);
    applyMute();
}

void MainView::applyMute()
{
    if (sound_ != nullptr)
    {
        sound_->setMuted(muted_ || screen_ == Screen::tuner);
    }
}

void MainView::showChannel(engine::Channel channel)
{
    channel_ = channel;
    screen_ = Screen::main;
    if (sound_ != nullptr)
    {
        sound_->play(channel);
        untilStatus_ = 0.0f;
    }
    refresh();
}

void MainView::showScreen(Screen screen)
{
    screen_ = screen == Screen::tuner && channel_ == engine::Channel::mic ? Screen::main : screen;
    refresh();
}

void MainView::setMuted(bool muted)
{
    (channel_ == engine::Channel::mic ? micMuted_ : muted_) = muted;
    refresh();
}

void MainView::setNotice(const juce::String& notice)
{
    if (notice != notice_)
    {
        notice_ = notice;
        repaint(noticeArea);
    }
}

void MainView::choose(Setting setting, int index)
{
    if (sound_ == nullptr || index < 0)
    {
        return;
    }
    const auto i = static_cast<std::size_t>(index);
    app::Preferences p = sound_->preferences();
    if (setting == Setting::card && i < cardNames_.size())
    {
        p.input = cardNames_[i] == p.card ? p.input : 0;
        p.card = cardNames_[i];
    }
    else if (setting == Setting::input)
    {
        p.input = static_cast<unsigned>(index);
    }
    else if (setting == Setting::response)
    {
        p.period = periods.at(i);
    }
    else if (setting == Setting::rate)
    {
        p.rate = rates.at(i);
    }
    sound_->change(p);
    untilStatus_ = 0.0f;
}

void MainView::showStatus(const app::audio::Status& status)
{
    using enum app::audio::State;
    const app::Preferences& p = sound_->preferences();
    const juce::String card = text(status.card.name);
    const bool guitar = channel_ == engine::Channel::guitar;

    juce::String notice;
    switch (status.state)
    {
    case off:
        break;
    case starting:
        notice = "Connecting to " + card;
        break;
    case running:
        notice = card + ", " + juce::String(status.format.delayMs, 1) + " ms";
        if (status.dropouts > 0)
        {
            notice << "\n" << status.dropouts << (status.dropouts == 1 ? " dropout" : " dropouts");
        }
        break;
    case noCard:
        notice = card.isEmpty() ? juce::String("Plug in an audio interface") : "Plug in " + card;
        break;
    case busy:
        notice = "Another program is using " + card;
        break;
    case failed:
        notice = card + " did not start. Try another sample rate or response in Settings.";
        break;
    }
    if (guitar && status.state == running)
    {
        if (tooLoud_ > 0.0f)
        {
            notice = "Too loud. Turn down the gain on " + card + ".";
        }
        else if (!status.card.usb) // its own microphone and speakers sit next to each other
        {
            notice << "\nUse headphones, or the speakers may howl.";
        }
        else if (muted_ && sound_->firstStart())
        {
            notice << "\nMuted for the first start";
        }
    }
    setNotice(notice);

    if (!settings_.isVisible())
    {
        return;
    }
    juce::StringArray names;
    cardNames_.clear();
    for (const app::audio::Card& found : status.cards)
    {
        names.add(text(found.name));
        cardNames_.push_back(found.name);
    }
    const std::string& chosen = p.card.empty() ? status.card.name : p.card;
    if (!chosen.empty() && std::ranges::find(cardNames_, chosen) == cardNames_.end())
    {
        names.add(text(chosen) + " (not plugged in)");
        cardNames_.push_back(chosen);
    }
    if (names.isEmpty())
    {
        settings_.showOff(Setting::card, "None found");
    }
    else
    {
        settings_.show(Setting::card, names,
                       static_cast<int>(std::ranges::find(cardNames_, chosen) - cardNames_.begin()));
    }
    juce::StringArray inputs;
    for (unsigned i = 0; i < juce::jmax(status.format.inputs, p.input + 1); ++i)
    {
        inputs.add("Input " + juce::String(i + 1));
    }
    settings_.show(Setting::input, inputs, static_cast<int>(p.input));
    settings_.show(Setting::response, {"Fastest", "Balanced", "Safest"},
                   static_cast<int>(std::ranges::find(periods, p.period) - periods.begin()));
    settings_.show(Setting::rate, {"44.1 kHz", "48 kHz", "96 kHz"},
                   static_cast<int>(std::ranges::find(rates, p.rate) - rates.begin()));
    settings_.setNote(status.state == running && !status.realtime
                          ? "This system gives the sound no priority, so it may crackle. Choose Safest."
                          : juce::String());
}

void MainView::timerCallback()
{
    const double now = juce::Time::getMillisecondCounterHiRes();
    const double seconds = juce::jlimit(0.0, 0.05, (now - lastTick_) / 1000.0);
    lastTick_ = now;
    tick(static_cast<float>(seconds));
}

void MainView::tick(float seconds)
{
    const bool guitar = channel_ == engine::Channel::guitar;
    Levels levels;
    if (demo_)
    {
        levels = signal_.next(seconds, guitar);
        const bool silent = (guitar ? muted_ : micMuted_) || screen_ == Screen::tuner;
        levels.out = silent ? 0.0f : levels.out * (0.45f + static_cast<float>(volume_.getValue()) / 180.0f);
    }
    else if (sound_ != nullptr)
    {
        const float peak = sound_->takeInputPeak();
        tooLoud_ = peak >= 0.99f ? 3.0f : tooLoud_ - seconds;
        untilStatus_ -= seconds;
        if (untilStatus_ <= 0.0f)
        {
            untilStatus_ = 0.2f;
            showStatus(sound_->status());
        }
        levels = {meterLevel(peak), meterLevel(sound_->takeOutputPeak()), true};
    }
    in_.show(levels.in, seconds);
    out_.show(levels.out, seconds);
    if (board_.isVisible())
    {
        board_.show({in_.needle(), out_.needle(), levels.live}, seconds);
    }
    if (desk_.isVisible())
    {
        desk_.show(levels);
    }
    if (demo_ && tuner_.isVisible())
    {
        constexpr std::array<float, 6> demoCents{-14, -22, 0, 9, 0, -6};
        tuner_.setCents(demoCents[static_cast<std::size_t>(tuner_.string())]);
    }
}

bool MainView::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress('z', juce::ModifierKeys::ctrlModifier, 0))
    {
        model_.undo();
        return true;
    }
    if (key == juce::KeyPress::escapeKey && screen_ != Screen::main)
    {
        showScreen(Screen::main);
        return true;
    }
    if (key.getModifiers().isAnyModifierKeyDown())
    {
        return false;
    }
    const juce::juce_wchar c = juce::CharacterFunctions::toLowerCase(static_cast<juce::juce_wchar>(key.getKeyCode()));
    if (c == 'm')
    {
        setMuted(!(channel_ == engine::Channel::mic ? micMuted_ : muted_));
        return true;
    }
    if (c == 't' && channel_ == engine::Channel::guitar)
    {
        showScreen(screen_ == Screen::tuner ? Screen::main : Screen::tuner);
        return true;
    }
    if (c >= '1' && c <= '9' && board_.isVisible())
    {
        const std::vector<app::EffectId> order = model_.order();
        const auto index = static_cast<std::size_t>(c - '1');
        if (index < order.size() && heldKey_ != key.getKeyCode()) // holding the key does not repeat
        {
            releaseHeldKey();
            heldKey_ = key.getKeyCode();
            heldPedal_ = order[index];
            board_.pedal(heldPedal_)->footswitch().press();
        }
        return true;
    }
    return false;
}

bool MainView::keyStateChanged(bool)
{
    if (heldKey_ != 0 && !juce::KeyPress::isKeyCurrentlyDown(heldKey_))
    {
        releaseHeldKey();
    }
    return false;
}

void MainView::releaseHeldKey()
{
    if (heldKey_ != 0)
    {
        heldKey_ = 0;
        if (PedalView* pedal = board_.pedal(heldPedal_))
        {
            pedal->footswitch().release();
        }
    }
}

void MainView::resized()
{
    guitar_.setBounds(30, 21, 90, 47);
    mic_.setBounds(120, 21, 66, 47);
    presets_.setBounds(226, 22, 190, 45);
    save_.setBounds(426, 23, save_.idealWidth(), 43);
    undo_.setBounds(save_.getRight(), 23, undo_.idealWidth(), 43);
    settingsKey_.setBounds(designWidth - 26 - settingsKey_.idealWidth(), 23, settingsKey_.idealWidth(), 43);
    tunerKey_.setBounds(settingsKey_.getX() - tunerKey_.idealWidth(), 23, tunerKey_.idealWidth(), 43);

    const juce::Rectangle<int> content(0, contentTop, designWidth, footerTop - contentTop + 24);
    board_.setBounds(content);
    desk_.setBounds(content.withTrimmedTop(-2));
    tuner_.setBounds(content);
    settings_.setBounds(content);

    in_.setBounds(21, footerTop + 9, 182, 102);
    out_.setBounds(217, footerTop + 9, 182, 102);
    volume_.setBounds(896, footerTop + 38, 176, 44);
    mute_.setBounds(designWidth - 26 - 110, footerTop + 30, 113, 62);
}

void MainView::paint(juce::Graphics& g)
{
    backdrop_.draw(
        g, getLocalBounds(), 0,
        [this](juce::Graphics& p)
        {
            const juce::Rectangle<float> area = getLocalBounds().toFloat();
            p.setGradientFill(radial(
                {area.getCentreX(), 0.0f}, area.getWidth() * 0.9f,
                {{0.0, juce::Colour(0xff4a4f4c)}, {0.55, juce::Colour(0xff343836)}, {1.0, juce::Colour(0xff262a28)}}));
            p.fillAll();
            juce::Path all;
            all.addRectangle(area);
            fillTexture(p, all, Texture::grain, 0.05f);
            const juce::Rectangle<float> footer = area.withTop(static_cast<float>(footerTop));
            p.setGradientFill(vertical(footer, {{0.0, juce::Colour(0xff2d3130)}, {1.0, juce::Colour(0xff1e2120)}}));
            p.fillRect(footer);
            p.setColour(light(0.16f));
            p.fillRect(footer.withHeight(1.0f));
            const juce::Rectangle<float> tabs(26.0f, 18.0f, 164.0f, 53.0f);
            p.setColour(light(0.12f));
            p.fillRoundedRectangle(tabs.translated(0, 1.0f), 5.0f);
            p.setColour(juce::Colour(0xff1b1e1d));
            p.fillRoundedRectangle(tabs, 5.0f);
        });
    g.setColour(colour::onBoard);
    g.setFont(font(Face::normal, 500, 16));
    g.drawFittedText(notice_, noticeArea, juce::Justification::centredLeft, 3, 1.0f);
    g.drawText("Volume", 800, footerTop, 90, 120, juce::Justification::centredRight, false);
    g.drawText(volume_.getTextFromValue(volume_.getValue()), volume_.getRight() + 6, footerTop, 60, 120,
               juce::Justification::centredLeft, false);
}
} // namespace rig::ui
