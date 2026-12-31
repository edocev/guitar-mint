#include "app/RigModel.h"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <limits>

using namespace rig::app;
using enum EffectId;

using Row = std::vector<EffectId>;

TEST_CASE("The rig starts on Crunch with nothing to undo or save")
{
    const RigModel model;
    CHECK(presetNames()[model.rig().preset] == "Crunch");
    CHECK(model.isOn(drive));
    CHECK_FALSE(model.isOn(chorus));
    CHECK_FALSE(model.canUndo());
    CHECK_FALSE(model.rig().edited);
}

TEST_CASE("The catalogue lists every item at its own position, with a valid starting value")
{
    for (std::size_t i = 0; i < effectCount; ++i)
    {
        CHECK(static_cast<std::size_t>(effects()[i].id) == i);
        CHECK(effects()[i].controls.size() <= maxControls);
    }
    for (std::size_t i = 0; i < amps().size(); ++i)
    {
        CHECK(static_cast<std::size_t>(amps()[i].look) == i);
        for (const auto list : {amps()[i].dials, amps()[i].switches})
        {
            CHECK(std::ranges::all_of(list, [](std::size_t c) { return c < ampControlCount; }));
        }
    }
    const RigModel model;
    for (const RigModel::Preset& preset : model.presets())
    {
        CHECK(preset.ampValues[4] > 0.0f);
        CHECK(preset.ampValues[5] > 0.0f); // also the controls its own amp does not have
    }
    for (std::size_t i = 0; i < micCount; ++i)
    {
        CHECK(static_cast<std::size_t>(micSections()[i].id) == i);
        for (const ControlSpec& c : micSections()[i].controls)
        {
            CHECK((c.low <= c.initial && c.initial <= c.high));
        }
    }
}

TEST_CASE("Values read the way a player expects")
{
    CHECK(valueText({"Gain", 5}, 5.04f) == "5.0");
    CHECK(valueText({"Time", 380, " ms", 40, 1200}, 380.4f) == "380 ms");
    CHECK(valueText({"High", 3, " dB", -12, 12}, 3) == "+3 dB");
    CHECK(valueText({"High", 3, " dB", -12, 12}, -0.2f) == "0 dB");
    CHECK(valueText({"Gain", 24, " dB", 0, 60}, 24) == "24 dB");
    CHECK(valueText({"Ratio", 3, ":1", 1, 12}, 3) == "3.0:1");
}

TEST_CASE("Turning one control is one undo step, a second turn is another")
{
    RigModel model;
    model.setValue(drive, 0, 5);
    model.setValue(drive, 0, 6);
    model.endGesture();
    model.setValue(drive, 0, 7);
    model.setValue(drive, 1, 1); // a different control ends the gesture by itself

    model.undo();
    CHECK(model.value(drive, 1) == 6.0f);
    CHECK(model.value(drive, 0) == 7.0f);
    model.undo();
    CHECK(model.value(drive, 0) == 6.0f);
    model.undo();
    CHECK(model.value(drive, 0) == 4.0f);
    CHECK_FALSE(model.canUndo());
    CHECK_FALSE(model.rig().edited);
}

TEST_CASE("Controls stay in range and ignore nonsense")
{
    RigModel model;
    model.setValue(echo, 0, 99999);
    CHECK(model.value(echo, 0) == 1200.0f);
    model.setValue(echo, 0, std::numeric_limits<float>::quiet_NaN());
    CHECK(model.value(echo, 0) == 1200.0f);
    model.setValue(gate, 2, 1); // the gate has two controls
    model.setAmpValue(99, 1);
    model.selectAmp(99);
    model.loadPreset(99);
    model.undo();
    CHECK_FALSE(model.canUndo());
}

TEST_CASE("A change to the same value is not a change")
{
    RigModel model;
    model.setValue(drive, 0, 4);
    model.selectAmp(0);
    model.place(gate, Side::beforeAmp, 0);
    CHECK_FALSE(model.canUndo());
}

TEST_CASE("Pedals move along the board and across the amp, but not off the ends")
{
    RigModel model;
    model.nudge(drive, 1);
    CHECK(model.rig().before == Row{gate, wah});
    CHECK(model.rig().after == Row{drive, chorus, echo, reverb});
    model.nudge(drive, -1);
    CHECK(model.rig().before == Row{gate, wah, drive});
    model.nudge(gate, 1);
    CHECK(model.rig().before == Row{wah, gate, drive});
    model.nudge(wah, -1);
    model.nudge(reverb, 1);
    CHECK(model.rig().before.front() == wah);
    CHECK(model.rig().after.back() == reverb);
    model.place(wah, Side::afterAmp, 99);
    CHECK(model.rig().after.back() == wah);
}

TEST_CASE("Pedals can be removed and added once each")
{
    RigModel model;
    CHECK(model.available() == Row{fuzz, phaser});
    model.add(fuzz, Side::beforeAmp);
    model.add(fuzz, Side::afterAmp);
    CHECK(model.rig().before == Row{gate, wah, drive, fuzz});
    CHECK(model.isOn(fuzz));
    model.remove(fuzz);
    model.remove(fuzz);
    CHECK(model.available() == Row{fuzz, phaser});
    model.undo();
    model.undo();
    CHECK_FALSE(model.canUndo());
}

TEST_CASE("Every pedal can leave the board")
{
    RigModel model;
    for (const EffectId id : model.order())
    {
        model.remove(id);
    }
    CHECK(model.order().empty());
    CHECK(model.available().size() == effectCount);
    model.nudge(gate, 1);
    CHECK(model.order().empty());
}

TEST_CASE("Presets bring pedals, amp and cabinet, and leave the mic alone")
{
    RigModel model;
    model.toggle(MicId::eq);
    model.loadPreset(3); // Space
    CHECK(amps()[model.rig().amp].look == AmpLook::american);
    CHECK(model.value(reverb, 0) == 9.0f);
    CHECK(model.isOn(echo));
    CHECK_FALSE(model.isOn(MicId::eq));
    model.undo();
    CHECK(amps()[model.rig().amp].look == AmpLook::british);
}

TEST_CASE("Saving keeps a changed preset for this session")
{
    RigModel model;
    model.setAmpValue(0, 9);
    CHECK(model.rig().edited);
    model.savePreset();
    CHECK_FALSE(model.rig().edited);
    model.loadPreset(0);
    model.loadPreset(1);
    CHECK(model.rig().ampValues[0] == 9.0f);
}

TEST_CASE("Mic changes can be undone but never mark the guitar preset as changed")
{
    RigModel model;
    model.toggle(MicId::gate);
    model.setValue(MicId::gain, 0, 40);
    CHECK_FALSE(model.rig().edited);
    model.toggle(MicId::gain); // no switch
    CHECK(model.isOn(MicId::gain));
    model.undo();
    model.undo();
    CHECK_FALSE(model.isOn(MicId::gate));
    CHECK_FALSE(model.canUndo());
}

TEST_CASE("Undo memory is limited and a long session stays correct")
{
    RigModel model;
    for (int i = 0; i < 301; ++i)
    {
        model.toggle(chorus);
    }
    int steps = 0;
    while (model.canUndo())
    {
        model.undo();
        ++steps;
    }
    CHECK(steps == 100);
}

TEST_CASE("Listeners hear about every change")
{
    RigModel model;
    int calls = 0;
    model.onChange = [&calls] { ++calls; };
    model.toggleAmp();
    model.setAmpValue(1, 2);
    model.selectCabinet(1);
    model.undo();
    CHECK(calls == 4);
}
