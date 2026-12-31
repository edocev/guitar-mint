#include "app/SoundsFile.h"
#include "app/files/CabinetFile.h"
#include "ui/MainView.h"

#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include <iostream>
#include <juce_audio_formats/juce_audio_formats.h>
#include <limits>

using namespace rig;
using namespace rig::ui;
using enum app::EffectId;

namespace
{
/// Sends the events a real mouse would, to whatever is under the point.
class Mouse
{
public:
    explicit Mouse(juce::Component& root) : root_(root) {}

    void press(juce::Component& target) { press(target, target.getLocalBounds().getCentre()); }
    void press(juce::Component& target, juce::Point<int> at)
    {
        const juce::Point<int> inRoot = root_.getLocalPoint(&target, at);
        juce::Component* hit = root_.getComponentAt(inRoot);
        REQUIRE((hit == &target || target.isParentOf(hit))); // nothing covers the control
        target_ = &target;
        down_ = now_ = at.toFloat();
        target.mouseEnter(event());
        target.mouseDown(event());
    }
    void drag(int dx, int dy)
    {
        now_ = down_.translated(static_cast<float>(dx), static_cast<float>(dy));
        target_->mouseDrag(event());
    }
    void release()
    {
        target_->mouseUp(event());
        target_->mouseExit(event());
    }
    void click(juce::Component& target)
    {
        press(target);
        release();
    }

private:
    juce::MouseEvent event()
    {
        const juce::Time when = juce::Time::getCurrentTime();
        return {juce::Desktop::getInstance().getMainMouseSource(),
                now_,
                juce::ModifierKeys::leftButtonModifier,
                juce::MouseInputSource::defaultPressure,
                juce::MouseInputSource::defaultOrientation,
                juce::MouseInputSource::defaultRotation,
                juce::MouseInputSource::defaultTiltX,
                juce::MouseInputSource::defaultTiltY,
                target_,
                target_,
                when,
                down_,
                when,
                1,
                now_ != down_};
    }
    juce::Component& root_;
    juce::Component* target_ = nullptr;
    juce::Point<float> down_, now_;
};

struct App
{
    MainView view{false};
    App() { view.setVisible(true); }
    Mouse mouse{view};
    app::RigModel& model = view.model();
    PedalView& pedal(app::EffectId id) { return *view.board().pedal(id); }
    bool key(int code, juce::ModifierKeys mods = {}) { return view.keyPressed(juce::KeyPress(code, mods, 0)); }
    juce::Image picture() { return view.createComponentSnapshot(view.getLocalBounds(), true, 1.0f); }
};

void save(const juce::Image& image, const juce::String& name)
{
    const juce::String folder = juce::SystemStats::getEnvironmentVariable("RIG_SHOTS", {});
    if (folder.isNotEmpty())
    {
        const juce::File file = juce::File(folder).getChildFile(name + ".png");
        file.deleteFile();
        juce::FileOutputStream out(file);
        juce::PNGImageFormat().writeImageToStream(image, out);
    }
}

/// How many pixels differ between two pictures of the same size, inside an area.
int difference(const juce::Image& a, const juce::Image& b, juce::Rectangle<int> area)
{
    int count = 0;
    for (int y = area.getY(); y < area.getBottom(); ++y)
    {
        for (int x = area.getX(); x < area.getRight(); ++x)
        {
            count += a.getPixelAt(x, y) != b.getPixelAt(x, y) ? 1 : 0;
        }
    }
    return count;
}

float contrast(juce::Colour a, juce::Colour b)
{
    const auto luminance = [](juce::Colour c)
    {
        const auto linear = [](float v) { return v <= 0.03928f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * linear(c.getFloatRed()) + 0.7152f * linear(c.getFloatGreen()) +
               0.0722f * linear(c.getFloatBlue());
    };
    const float x = luminance(a);
    const float y = luminance(b);
    return (juce::jmax(x, y) + 0.05f) / (juce::jmin(x, y) + 0.05f);
}
} // namespace

TEST_CASE("A footswitch acts on the way down, stays down while held and springs back")
{
    App app;
    Footswitch& button = app.pedal(chorus).footswitch();
    app.mouse.press(button);
    CHECK(app.model.isOn(chorus));
    CHECK(button.getToggleState());
    CHECK(button.isDown());
    app.mouse.release();
    CHECK_FALSE(button.isDown());
    CHECK(app.model.isOn(chorus)); // letting go changes nothing
    app.mouse.click(button);
    CHECK_FALSE(app.model.isOn(chorus));
}

TEST_CASE("Switching a pedal changes its light and never its paint")
{
    App app;
    PedalView& pedal = app.pedal(chorus);
    const juce::Image off = app.picture();
    app.mouse.click(pedal.footswitch());
    const juce::Image on = app.picture();
    const juce::Rectangle<int> whole = app.view.getLocalArea(&pedal, pedal.body());
    const juce::Rectangle<int> light =
        app.view.getLocalArea(&pedal.footswitch(), pedal.footswitch().lampArea()).expanded(2);
    const juce::Rectangle<int> cap =
        app.view.getLocalArea(&pedal.footswitch(), pedal.footswitch().switchArea()).expanded(6);
    CHECK(difference(off, on, light) > 100);
    CHECK(difference(off, on, whole.withBottom(cap.getY() - 1)) == 0);
}

TEST_CASE("Knobs turn with the mouse, a drag is one undo step, a double click resets")
{
    App app;
    Dial& knob = app.pedal(drive).dial(0);
    app.mouse.press(knob);
    app.mouse.drag(0, -20);
    app.mouse.drag(0, -50);
    app.mouse.release();
    CHECK(app.model.value(drive, 0) > 6.0f);
    CHECK(app.view.undoKey().isVisible());
    CHECK(app.view.saveKey().isVisible());
    app.mouse.click(app.view.undoKey());
    CHECK(app.model.value(drive, 0) == 4.0f);
    CHECK_FALSE(app.view.undoKey().isVisible());
    CHECK_FALSE(app.view.saveKey().isVisible());
}

TEST_CASE("Every control answers to the keyboard and has a name")
{
    App app;
    int checked = 0;
    const std::function<void(juce::Component&)> visit = [&](juce::Component& c)
    {
        if (auto* slider = dynamic_cast<juce::Slider*>(&c))
        {
            const double before = slider->getValue();
            CHECK(slider->getWantsKeyboardFocus());
            CHECK(slider->getTitle().isNotEmpty());
            slider->keyPressed(
                juce::KeyPress(before < slider->getMaximum() ? juce::KeyPress::upKey : juce::KeyPress::downKey));
            CHECK(slider->getValue() != before);
            ++checked;
        }
        else if (auto* button = dynamic_cast<juce::Button*>(&c))
        {
            CHECK(button->getWantsKeyboardFocus());
            CHECK(button->getTitle().isNotEmpty());
            ++checked;
        }
        else if (auto* box = dynamic_cast<juce::ComboBox*>(&c))
        {
            CHECK(box->getTitle().isNotEmpty());
            ++checked;
            return;
        }
        for (juce::Component* child : c.getChildren())
        {
            visit(*child);
        }
    };
    visit(app.view);
    CHECK(checked > 70);
}

TEST_CASE("Dragging a pedal moves it along the board and past the amp")
{
    App app;
    PedalView& pedal = app.pedal(gate);
    const int echoX = app.pedal(echo).getBounds().getCentreX();
    app.mouse.press(pedal.handle());
    app.mouse.drag(echoX + 40 - pedal.getBounds().getCentreX(), 0);
    app.mouse.release();
    CHECK(app.model.rig().before == std::vector{wah, drive});
    CHECK(app.model.rig().after == std::vector{chorus, echo, gate, reverb});
    app.model.undo();
    CHECK(app.model.rig().before.front() == gate);
}

TEST_CASE("A pedal dropped where it was changes nothing and returns to its place")
{
    App app;
    PedalView& pedal = app.pedal(wah);
    const juce::Rectangle<int> home = pedal.getBounds();
    app.mouse.press(pedal.handle());
    app.mouse.drag(10, 3);
    CHECK(pedal.getBounds() != home);
    app.mouse.release();
    CHECK(pedal.getBounds() == home);
    CHECK_FALSE(app.model.canUndo());
}

TEST_CASE("Any number of pedals fits on the board without overlapping")
{
    App app;
    const auto check = [&app]
    {
        const std::vector<app::EffectId> order = app.model.order();
        int right = 0;
        for (const app::EffectId id : order)
        {
            PedalView& pedal = app.pedal(id);
            const juce::Rectangle<int> body = pedal.body() + pedal.getPosition();
            CHECK(body.getX() >= right + 12);
            CHECK(body.getRight() <= MainView::designWidth - 26);
            CHECK(body.getWidth() >= 120);
            right = body.getRight();
            const Footswitch& button = pedal.footswitch();
            CHECK(button.switchArea().getWidth() >= 50);
            CHECK(button.lampArea().getCentreX() + 11 < button.switchArea().getX() + 6);
        }
    };
    check();
    app.model.add(fuzz, app::Side::beforeAmp);
    check();
    app.model.add(phaser, app::Side::beforeAmp);
    check();
    save(app.picture(), "eight-pedals");
    for (const app::EffectId id : app.model.order())
    {
        app.model.place(id, app::Side::beforeAmp, 0);
    }
    check(); // all on one side
    save(app.picture(), "one-side");
    for (const app::EffectId id : app.model.order())
    {
        app.model.remove(id);
        check();
    }
    CHECK(app.view.board().addKey(app::Side::beforeAmp).isVisible());
    save(app.picture(), "empty-board");
}

TEST_CASE("Each amp has its own look, and choosing one keeps the knobs")
{
    App app;
    AmpPanel& amp = app.view.board().amp();
    const juce::Rectangle<int> area = app.view.getLocalArea(&amp, amp.getLocalBounds().reduced(26));
    std::vector<juce::Image> pictures;
    for (std::size_t i = 0; i < app::amps().size(); ++i)
    {
        amp.amps().setSelectedId(static_cast<int>(i) + 1, juce::sendNotificationSync);
        CHECK(app.model.rig().amp == i);
        CHECK(app.model.rig().ampValues[0] == 5.0f);
        pictures.push_back(app.picture());
        save(pictures.back().getClippedImage(area), "amp-" + juce::String(static_cast<int>(i)));
    }
    for (std::size_t i = 1; i < pictures.size(); ++i)
    {
        CHECK(difference(pictures[0], pictures[i], area) > area.getWidth() * area.getHeight() / 3);
    }
}

TEST_CASE("Presets load from the list, and undo puts the list back")
{
    App app;
    app.view.presets().setSelectedId(4, juce::sendNotificationSync);
    CHECK(app.model.value(reverb, 0) == 9.0f);
    CHECK(app.pedal(reverb).dial(0).getValue() == 9.0);
    CHECK(app.key('z', juce::ModifierKeys::ctrlModifier));
    CHECK(app.view.presets().getSelectedId() == 2);
    CHECK(app.pedal(reverb).dial(0).getValue() == 4.5);
}

TEST_CASE("Number keys press pedals once, however long they are held")
{
    App app;
    CHECK(app.key('4'));
    CHECK(app.key('4')); // auto repeat
    CHECK(app.model.isOn(chorus));
    CHECK(app.pedal(chorus).footswitch().isDown());
    app.view.keyStateChanged(false);
    CHECK_FALSE(app.pedal(chorus).footswitch().isDown());
    CHECK(app.key('9')); // no ninth pedal
    app.view.showChannel(engine::Channel::mic);
    CHECK_FALSE(app.key('1'));
}

TEST_CASE("Tuner, settings and mute")
{
    App app;
    CHECK(app.key('t'));
    CHECK(app.view.screen() == MainView::Screen::tuner);
    CHECK(app.view.tuner().verdict() == "Play a string");
    app.view.tuner().hear(82.4069f * std::exp2(-21.6f / 1200.0f), 0.07f);
    CHECK(app.view.tuner().verdict() == "22 cents flat");
    app.view.tuner().hear(110.05f, 0.07f);
    CHECK(app.view.tuner().verdict() == "In tune");
    CHECK(app.key(juce::KeyPress::escapeKey));
    CHECK(app.view.screen() == MainView::Screen::main);
    app.mouse.click(app.view.muteKey());
    CHECK(app.view.muted());
    CHECK_FALSE(app.view.micMuted());
}

TEST_CASE("The mic desk folds sections that are off and says when you are muted")
{
    App app;
    app.view.showChannel(engine::Channel::mic);
    MicDesk& desk = app.view.desk();
    CHECK(desk.dial(app::MicId::compressor, 0).isVisible());
    CHECK_FALSE(desk.dial(app::MicId::deEsser, 0).isVisible());
    app.mouse.click(desk.heading(app::MicId::deEsser));
    CHECK(desk.dial(app::MicId::deEsser, 0).isVisible());
    CHECK(desk.sign() == "Calls can hear you");
    app.mouse.click(desk.muteKey());
    CHECK(desk.sign() == "You are muted");
    CHECK_FALSE(app.view.muted());
    save(app.picture(), "mic-muted");
}

TEST_CASE("Mic sections fit with everything on and everything off")
{
    App app;
    app.view.showChannel(engine::Channel::mic);
    MicDesk& desk = app.view.desk();
    const auto check = [&desk]
    {
        int right = 0;
        for (const app::MicSpec& spec : app::micSections())
        {
            const juce::Rectangle<int> heading = desk.heading(spec.id).getBounds();
            CHECK(heading.getX() >= right);
            CHECK(heading.getRight() <= MainView::designWidth - 26);
            right = heading.getRight();
        }
    };
    for (const bool on : {true, false})
    {
        for (const app::MicSpec& spec : app::micSections())
        {
            if (spec.id != app::MicId::gain && app.model.isOn(spec.id) != on)
            {
                app.model.toggle(spec.id);
            }
        }
        check();
        save(app.picture(), on ? "mic-all-on" : "mic-all-off");
    }
}

TEST_CASE("Meters rest at zero without sound and move with the demo signal")
{
    MainView quiet(false);
    MainView demo(true);
    const juce::Image before = demo.createComponentSnapshot(demo.getLocalBounds());
    const juce::Image still = quiet.createComponentSnapshot(quiet.getLocalBounds());
    for (int i = 0; i < 90; ++i)
    {
        quiet.tick(1.0f / 60.0f);
        demo.tick(1.0f / 60.0f);
    }
    const juce::Rectangle<int> meters(0, 722, 420, 120);
    CHECK(difference(still, quiet.createComponentSnapshot(quiet.getLocalBounds()), quiet.getLocalBounds()) == 0);
    CHECK(difference(before, demo.createComponentSnapshot(demo.getLocalBounds()), meters) > 200);
}

TEST_CASE("Paint and lettering have enough contrast")
{
    for (const app::EffectSpec& spec : app::effects())
    {
        CHECK(contrast(paintOf(spec.family), inkOn(spec.family)) >= 4.5f);
    }
}

TEST_CASE("Pictures of every screen")
{
    App app;
    save(app.picture(), "guitar");
    app.view.showScreen(MainView::Screen::settings);
    save(app.picture(), "settings");
    app.view.showScreen(MainView::Screen::tuner);
    app.view.tuner().hear(46.0f, 0.07f);
    save(app.picture(), "tuner");
    app.view.showChannel(engine::Channel::mic);
    save(app.picture(), "mic");
    CHECK(app.picture().getBounds() == app.view.getLocalBounds());
}

namespace
{
/// JUCE only logs its internal checks. Here they fail the run.
struct AssertionCounter final : juce::Logger
{
    void logMessage(const juce::String& message) override
    {
        failures += message.contains("Assertion failure") ? 1 : 0;
        std::cerr << message << std::endl;
    }
    int failures = 0;
};
} // namespace

int main(int argc, char* argv[])
{
    AssertionCounter log;
    juce::Logger::setCurrentLogger(&log);
    const juce::ScopedJuceInitialiser_GUI juce;
    Look look;
    juce::LookAndFeel::setDefaultLookAndFeel(&look);
    setCalm(true); // no waiting for animations
    const int result = Catch::Session().run(argc, argv);
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
    juce::Logger::setCurrentLogger(nullptr);
    return result != 0 ? result : (log.failures > 0 ? 1 : 0);
}

TEST_CASE("Meters follow their printed scale")
{
    const auto peak = [](float db) { return std::pow(10.0f, db / 20.0f); };
    const auto near = [](float a, float b) { return std::abs(a - b) < 0.002f; };
    CHECK(meterLevel(0.0f) == 0.0f);
    CHECK(near(meterLevel(peak(-30)), 0.2f));
    CHECK(near(meterLevel(peak(-20)), 0.4f));
    CHECK(near(meterLevel(peak(-10)), 0.6f));
    CHECK(near(meterLevel(peak(-3)), 0.8f));
    CHECK(near(meterLevel(1.0f), 1.0f));
    CHECK(meterLevel(50.0f) == 1.0f);
    CHECK(meterLevel(std::numeric_limits<float>::quiet_NaN()) == 0.0f);
}

TEST_CASE("Settings report choices and keep an open list steady")
{
    SettingsScreen screen;
    int chosen = -1;
    screen.onChoose = [&chosen](Setting setting, int index)
    {
        CHECK(setting == Setting::rate);
        chosen = index;
    };
    CHECK_FALSE(screen.row(Setting::rate).isEnabled());
    screen.show(Setting::rate, {"44.1 kHz", "48 kHz"}, 1);
    CHECK(screen.row(Setting::rate).isEnabled());
    CHECK(chosen == -1); // showing is not choosing
    screen.row(Setting::rate).setSelectedId(1, juce::sendNotificationSync);
    CHECK(chosen == 0);
    screen.showOff(Setting::rate, "None");
    CHECK_FALSE(screen.row(Setting::rate).isEnabled());
    CHECK(screen.row(Setting::rate).getText() == "None");
}

TEST_CASE("Preferences survive saving, and a damaged file gives the defaults")
{
    const juce::TemporaryFile temporary(".json");
    const juce::File file = temporary.getFile();
    CHECK(app::Preferences::load(file) == app::Preferences{});
    const app::Preferences mine{"Card \"1\"", 1, 64, 96000, 42.0f, "/a/b.nam", "/c d.wav", true, true, 61.0f};
    REQUIRE(mine.save(file));
    CHECK(app::Preferences::load(file) == mine);
    file.replaceWithText("{ \"period\": 7, \"rate\": -1, \"volume\": 900, \"input\": \"x\"");
    CHECK(app::Preferences::load(file) == app::Preferences{});
    file.replaceWithText("{ \"period\": 7, \"rate\": -1, \"volume\": 900 }");
    const app::Preferences repaired = app::Preferences::load(file);
    CHECK(repaired.period == 128);
    CHECK(repaired.rate == 48000);
    CHECK(repaired.volume == 100.0f);
}

TEST_CASE("A speaker recording that claims impossible sizes is refused")
{
    // An RF64 file with 65535 channels, a rate of 4 GHz and 2^60 bytes of sound, in 80 bytes.
    juce::MemoryOutputStream out;
    out.write("RF64", 4);
    out.writeInt(-1);
    out.write("WAVEds64", 8);
    out.writeInt(28);
    out.writeInt64(1LL << 60);
    out.writeInt64(1LL << 60);
    out.writeInt64(1LL << 44);
    out.writeInt(0);
    out.write("fmt ", 4);
    out.writeInt(16);
    out.writeShort(1);
    out.writeShort(static_cast<short>(65535));
    out.writeInt(-16);
    out.writeInt(-1);
    out.writeShort(static_cast<short>(65534));
    out.writeShort(16);
    out.write("data", 4);
    out.writeInt(-1);
    const juce::TemporaryFile temporary(".wav");
    REQUIRE(temporary.getFile().replaceWithData(out.getData(), out.getDataSize()));
    CHECK(app::loadCabinet(temporary.getFile(), 48000.0).impulse == nullptr);
}

TEST_CASE("A file that ended the program while it was opened is not opened again at the next start")
{
    const juce::File folder = juce::File::createTempFile("");
    REQUIRE(folder.createDirectory());
    app::Preferences p;
    p.mic = true;
    p.capture = "/no/such.nam";
    p.cabinet = "/no/such.wav";
    REQUIRE(p.save(folder.getChildFile("settings.json")));
    folder.getChildFile("opening-capture").create();
    {
        const app::Sound sound(folder);
        CHECK_FALSE(sound.hasCapture());
        CHECK(sound.hasCabinet());
    }
    CHECK_FALSE(folder.getChildFile("opening-capture").exists());
    CHECK_FALSE(folder.getChildFile("opening-cabinet").exists());
    CHECK(app::Preferences::load(folder.getChildFile("settings.json")).capture.empty());
    folder.deleteRecursively();
}

TEST_CASE("Sounds survive saving, and a damaged file cannot break anything")
{
    app::RigModel first;
    first.loadPreset(2);
    first.add(fuzz, app::Side::afterAmp);
    first.setAmpValue(0, 9.5f);
    first.savePreset();
    first.loadPreset(3);
    first.toggle(phaser);
    first.selectCabinet(1);
    first.toggle(app::MicId::deEsser);
    first.setValue(app::MicId::gain, 0, 31.0f);
    app::RigModel second;
    REQUIRE(app::soundsFromText(app::soundsToText(first), second));
    CHECK(second.rig() == first.rig());
    CHECK(second.presets() == first.presets());
    CHECK_FALSE(second.canUndo());

    const app::RigModel fresh;
    for (const char* text : {"", "hello", "[]", "{}", "{\"version\": 2}"})
    {
        app::RigModel model;
        CHECK_FALSE(app::soundsFromText(text, model));
        CHECK(model.rig() == fresh.rig());
    }
    app::RigModel odd;
    REQUIRE(app::soundsFromText(R"({"version": 1, "preset": "Nope", "now": {"before the amp": ["Echo", "Echo", 7],
        "after the amp": ["Echo"], "effects": 5, "amp": {"type": "Nope", "Gain": 9999, "Bass": -5}}, "mic": [1]})",
                                odd));
    CHECK(odd.rig().before == std::vector{echo});
    CHECK(odd.rig().after.empty());
    CHECK(odd.rig().ampValues[0] == 10.0f);
    CHECK(odd.rig().ampValues[1] == 0.0f);
    CHECK(odd.rig().micValues == fresh.rig().micValues);
}

TEST_CASE("Speaker recordings load, and other files are refused with a reason")
{
    const juce::TemporaryFile temporary(".wav");
    const juce::File file = temporary.getFile();
    CHECK(app::loadCabinet(file, 48000.0).impulse == nullptr);
    file.replaceWithText("not a sound");
    CHECK(app::loadCabinet(file, 48000.0).problem.isNotEmpty());
    file.deleteFile();
    const auto write = [&file](float level)
    {
        file.deleteFile();
        std::unique_ptr<juce::OutputStream> out = file.createOutputStream();
        const auto writer = juce::WavAudioFormat().createWriterFor(
            out, juce::AudioFormatWriterOptions{}.withSampleRate(44100.0).withNumChannels(2).withBitsPerSample(24));
        REQUIRE(writer != nullptr);
        juce::AudioBuffer<float> sound(2, 30000);
        sound.clear();
        sound.setSample(0, 0, level);
        writer->writeFromAudioSampleBuffer(sound, 0, 30000);
    };
    write(0.5f);
    const app::LoadedCabinet loaded = app::loadCabinet(file, 48000.0);
    REQUIRE(loaded.impulse != nullptr);
    CHECK(loaded.impulse->rate() == 48000.0);
    write(0.0f);
    CHECK(app::loadCabinet(file, 48000.0).impulse == nullptr);
}

TEST_CASE("Starting with the computer is one file that comes and goes")
{
    const juce::TemporaryFile temporary(".desktop");
    const app::Autostart autostart(temporary.getFile());
    CHECK_FALSE(autostart.on());
    REQUIRE(autostart.set(true, juce::File("/opt/my \"best\" 100%/app")));
    CHECK(autostart.on());
    CHECK(temporary.getFile().loadFileAsString().contains(R"(Exec="/opt/my \\"best\\" 100%%/app" --hidden)"));
    REQUIRE(autostart.set(false, {}));
    CHECK_FALSE(autostart.on());
}

TEST_CASE("The tuner names any note by itself, for every instrument and tuning")
{
    TunerScreen tuner;
    CHECK(tuner.noteName().isEmpty());
    for (const auto& [hz, name] : {std::pair{27.5f, "A0"},
                                   {30.868f, "B0"},
                                   {41.203f, "E1"},
                                   {46.249f, "F#1"},
                                   {55.0f, "A1"},
                                   {73.416f, "D2"},
                                   {82.407f, "E2"},
                                   {97.999f, "G2"},
                                   {138.591f, "C#3"},
                                   {329.628f, "E4"}})
    {
        tuner.hear(hz, 0.07f);
        CHECK(tuner.noteName() == name);
        CHECK(tuner.verdict() == "In tune");
    }
    tuner.hear(83.5f, 0.07f);
    CHECK(tuner.noteName() == "E2");
    CHECK(tuner.verdict() == "23 cents sharp");
    for (int i = 0; i < 10; ++i)
    {
        tuner.hear({}, 0.07f);
    }
    CHECK(tuner.verdict() == "23 cents sharp"); // still readable
    for (int i = 0; i < 20; ++i)
    {
        tuner.hear({}, 0.07f);
    }
    CHECK(tuner.verdict() == "Play a string");
}

TEST_CASE("Halfway between two notes the tuner does not flicker")
{
    TunerScreen tuner;
    const auto play = [&tuner](float cents) { tuner.hear(110.0f * std::exp2(cents / 1200.0f), 0.07f); };
    play(48.0f);
    play(52.0f);
    CHECK(tuner.noteName() == "A2");
    play(65.0f);
    CHECK(tuner.noteName() == "A#2");
    play(52.0f);
    CHECK(tuner.noteName() == "A#2");
}

TEST_CASE("Choosing your own amp without a file asks for one and keeps the amp in use")
{
    App app;
    AmpPanel& amp = app.view.board().amp();
    int asked = 0;
    amp.onOpenCapture = [&asked] { ++asked; };
    amp.amps().setSelectedId(5, juce::sendNotificationSync);
    CHECK(asked == 1);
    CHECK(app.model.rig().amp == 0);
    amp.showFiles("Plexi", {});
    CHECK(amp.amps().getItemText(4) == "Plexi");
    amp.amps().setSelectedId(5, juce::sendNotificationSync);
    CHECK(app.model.rig().amp == 4);
    amp.amps().setSelectedId(100, juce::sendNotificationSync);
    CHECK(asked == 2);
    CHECK(app.model.rig().amp == 4);
}

TEST_CASE("The bass amp has its own controls, and its switches are one undo step each")
{
    App app;
    AmpPanel& amp = app.view.board().amp();
    CHECK_FALSE(amp.dial(5).isVisible());
    CHECK_FALSE(amp.option(8).isVisible());
    app.view.presets().setSelectedId(6, juce::sendNotificationSync);
    CHECK(app::amps()[app.model.rig().amp].look == app::AmpLook::bass);
    CHECK(app::cabinets()[app.model.rig().cabinet] == "4x10 bass");
    int right = 0;
    for (const std::size_t i : app::amps()[app.model.rig().amp].dials)
    {
        CHECK(amp.dial(i).isVisible());
        CHECK(amp.dial(i).getX() >= right);
        CHECK(amp.dial(i).getWidth() >= 70);
        right = amp.dial(i).getRight();
    }
    CHECK(amp.option(8).getX() >= right);
    CHECK(amp.option(9).getToggleState());
    app.mouse.click(amp.option(8));
    app.mouse.click(amp.option(8));
    app.mouse.click(amp.option(8));
    CHECK(app.model.rig().ampValues[8] == 1.0f);
    CHECK(amp.option(8).getToggleState());
    app.model.undo();
    CHECK(app.model.rig().ampValues[8] == 0.0f);
    save(app.picture(), "bass");
    app.view.presets().setSelectedId(1, juce::sendNotificationSync);
    CHECK_FALSE(amp.dial(5).isVisible());
    CHECK(amp.dial(0).getWidth() == 108);
}
