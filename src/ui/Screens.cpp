#include "ui/Screens.h"

#include <array>
#include <cmath>

namespace rig::ui
{
namespace
{
constexpr std::array<const char*, 12> letters{"C", "C", "D", "D", "E", "F", "F", "G", "G", "A", "A", "B"};
constexpr std::array<bool, 12> sharps{false, true, false, true, false, false, true, false, true, false, true, false};

std::size_t place(const dsp::Note& note) // in the octave, from C
{
    return static_cast<std::size_t>(((note.number % 12) + 12) % 12);
}

juce::String octave(const dsp::Note& note)
{
    return juce::String(juce::roundToInt(std::floor(static_cast<float>(note.number) / 12.0f)) - 1);
}

const juce::Rectangle<int> displayArea(26, 6, 1212, 480);
constexpr int scaleLeft = 480;
constexpr int scaleWidth = 680;
} // namespace

void TunerScreen::hear(std::optional<float> hz, float seconds)
{
    const std::optional<dsp::Note> before = note_;
    if (!hz)
    {
        sinceNote_ += seconds;
        if (sinceNote_ > 1.5f) // a string fades before one is done reading
        {
            note_.reset();
        }
    }
    else
    {
        dsp::Note now = dsp::nearestNote(*hz);
        if (note_ && std::abs(dsp::centsFrom(*hz, note_->number)) < 60.0f)
        {
            now = {note_->number, dsp::centsFrom(*hz, note_->number)}; // no flicker halfway between two notes
        }
        if (note_ && note_->number == now.number && sinceNote_ < 0.3f && std::abs(now.cents - note_->cents) < 15.0f)
        {
            now.cents = note_->cents + (now.cents - note_->cents) * 0.35f;
        }
        note_ = now;
        sinceNote_ = 0.0f;
    }
    if (note_.has_value() != before.has_value() ||
        (note_ && (note_->number != before->number || !juce::exactlyEqual(note_->cents, before->cents))))
    {
        repaint();
    }
}

juce::String TunerScreen::noteName() const
{
    return note_ ? letters[place(*note_)] + juce::String(sharps[place(*note_)] ? "#" : "") + octave(*note_)
                 : juce::String();
}

juce::String TunerScreen::verdict() const
{
    if (!note_)
    {
        return "Play a string";
    }
    const int cents = juce::roundToInt(note_->cents);
    if (std::abs(cents) <= 2)
    {
        return "In tune";
    }
    return juce::String(std::abs(cents)) + (std::abs(cents) == 1 ? " cent" : " cents") +
           (cents < 0 ? " flat" : " sharp");
}

void TunerScreen::paint(juce::Graphics& g)
{
    display_.draw(g, displayArea.expanded(24), 0,
                  [](juce::Graphics& p)
                  {
                      const juce::Rectangle<float> area = displayArea.withZeroOrigin().translated(24, 24).toFloat();
                      shadow(p, rounded(area.expanded(5.0f), 14.0f), 0.45f, 20, 14);
                      p.setColour(light(0.18f));
                      p.fillRoundedRectangle(area.expanded(6.0f), 15.0f);
                      p.setColour(juce::Colour(0xff0b0d0c));
                      p.fillRoundedRectangle(area.expanded(5.0f), 14.0f);
                      p.setGradientFill(radial(
                          {area.getX() + area.getWidth() * 0.3f, area.getY() + area.getHeight() * 0.6f},
                          area.getWidth() * 0.6f, {{0.0, juce::Colour(0xff26302c)}, {1.0, juce::Colour(0xff0f1312)}}));
                      p.fillRoundedRectangle(area, 10.0f);
                  });
    glass_.draw(g, displayArea, 0,
                [](juce::Graphics& p) { glass(p, displayArea.withZeroOrigin().toFloat(), 10.0f, 0.4f); });

    g.setColour(colour::onBoard);
    if (note_)
    {
        const juce::Font big = font(Face::extraCondensed, 800, 420);
        const juce::String letter = letters[place(*note_)];
        const int width = juce::roundToInt(juce::GlyphArrangement::getStringWidth(big, letter));
        const int left = displayArea.getX() + 200 - (width + 70) / 2;
        g.setFont(big);
        g.drawText(letter, left, displayArea.getY(), width + 10, displayArea.getHeight(),
                   juce::Justification::centredLeft, false);
        g.setFont(font(Face::extraCondensed, 800, 130));
        if (sharps[place(*note_)])
        {
            g.drawText("#", left + width + 8, displayArea.getY() + 80, 80, 120, juce::Justification::centredLeft,
                       false);
        }
        g.drawText(octave(*note_), left + width + 8, displayArea.getY() + 270, 80, 120,
                   juce::Justification::centredLeft, false);
    }
    g.setFont(font(Face::extraCondensed, 800, 60));
    g.drawText(verdict(), scaleLeft, displayArea.getY() + 90, scaleWidth, 70, juce::Justification::centredLeft, false);

    const auto at = [](float cents)
    { return static_cast<float>(scaleLeft) + 20.0f + (cents + 50.0f) / 100.0f * static_cast<float>(scaleWidth - 40); };
    const auto base = static_cast<float>(displayArea.getY() + 290);
    for (int i = 0; i <= 20; ++i)
    {
        g.fillRect(juce::Rectangle<float>(i == 10 ? 8.0f : 2.0f, i % 5 == 0 ? 56.0f : 34.0f)
                       .withCentre({at(static_cast<float>(i) * 5.0f - 50.0f), 0.0f})
                       .withBottomY(base));
    }
    if (note_)
    {
        const bool good = std::abs(juce::roundToInt(note_->cents)) <= 2;
        const float x = at(juce::jlimit(-50.0f, 50.0f, note_->cents));
        juce::Path marker;
        marker.addTriangle(x - 15.0f, base - 90.0f, x + 15.0f, base - 90.0f, x, base - 63.0f);
        g.setColour(good ? juce::Colour(0xff4fd07f) : juce::Colour(0xffff6a50));
        g.fillPath(marker);
    }
}

SettingsScreen::SettingsScreen()
{
    for (const char* label : {"Audio interface", "Input", "Response", "Sample rate", "Start with the computer"})
    {
        auto choice = std::make_unique<DropDown>(label, DropDown::Style::display, 16.0f);
        const auto setting = static_cast<Setting>(rows_.size());
        choice->onChange = [this, setting, box = choice.get()]
        {
            if (onChoose)
            {
                onChoose(setting, box->getSelectedId() - 1);
            }
        };
        addAndMakeVisible(*choice);
        rows_.push_back({label, std::move(choice)});
        showOff(setting, {});
    }
}

void SettingsScreen::show(Setting setting, const juce::StringArray& choices, int selected)
{
    DropDown& box = row(setting);
    juce::StringArray now;
    for (int i = 0; i < box.getNumItems(); ++i)
    {
        now.add(box.getItemText(i));
    }
    if (now != choices) // leaves an open menu alone when nothing changed
    {
        box.clear(juce::dontSendNotification);
        box.addItemList(choices, 1);
    }
    box.setSelectedId(selected + 1, juce::dontSendNotification);
    box.setEnabled(true);
}

void SettingsScreen::showOff(Setting setting, const juce::String& text)
{
    if (!row(setting).isEnabled() && row(setting).getText() == text)
    {
        return;
    }
    show(setting, {text.isEmpty() ? juce::String("Not available") : text}, 0);
    row(setting).setEnabled(false);
}

void SettingsScreen::setNote(const juce::String& note)
{
    if (note != note_)
    {
        note_ = note;
        repaint();
    }
}

void SettingsScreen::resized()
{
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        rows_[i].choice->setBounds(26 + 420, 92 + static_cast<int>(i) * 66 + 11, 340, 44);
    }
}

void SettingsScreen::paint(juce::Graphics& g)
{
    g.setColour(colour::onBoard);
    g.setFont(font(Face::extraCondensed, 800, 60));
    g.drawText("Settings", 26, 0, 500, 72, juce::Justification::centredLeft, false);
    g.setFont(font(Face::normal, 700, 16));
    for (std::size_t i = 0; i < rows_.size(); ++i)
    {
        const int y = 92 + static_cast<int>(i) * 66;
        g.setColour(light(0.16f));
        g.fillRect(26, y, 760, 2);
        g.setColour(colour::onBoard);
        g.drawText(rows_[i].label, 26, y, 400, 66, juce::Justification::centredLeft, false);
    }
    g.setFont(font(Face::normal, 500, 16));
    g.drawText(note_, 26, 92 + 66 * 5 + 8, 760, 30, juce::Justification::centredLeft, false);
}
} // namespace rig::ui
