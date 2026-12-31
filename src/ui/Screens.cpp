#include "ui/Screens.h"

#include "dsp/core/Pitch.h"

#include <array>
#include <cmath>

namespace rig::ui
{
namespace
{
constexpr std::array<const char*, 6> strings{"E", "A", "D", "G", "B", "E"};
constexpr std::array<const char*, 6> bassStrings{"A", "B", "E", "A", "D", "G"};
static_assert(strings.size() == dsp::standardTuning.size() && bassStrings.size() == dsp::bassTuning.size());
const juce::Rectangle<int> displayArea(26, 6, 1212, 480);
constexpr int scaleLeft = 480;
constexpr int scaleWidth = 680;
} // namespace

TunerScreen::TunerScreen()
{
    for (std::size_t i = 0; i < strings.size(); ++i)
    {
        auto key = std::make_unique<Key>(strings[i], Key::Style::raised, 24.0f);
        key->setToggleable(true);
        key->onClick = [this, i]
        {
            picked_ = !(picked_ && string_ == static_cast<int>(i));
            setString(static_cast<int>(i));
            setCents({});
        };
        addAndMakeVisible(*key);
        keys_.push_back(std::move(key));
    }
    setBass(false);
    setString(1);
}

std::span<const float> TunerScreen::tuning() const noexcept
{
    return bass_ ? std::span<const float>(dsp::bassTuning) : std::span<const float>(dsp::standardTuning);
}

void TunerScreen::setBass(bool bass)
{
    const bool change = bass != bass_;
    bass_ = bass;
    const std::size_t count = tuning().size();
    for (std::size_t i = 0; i < keys_.size(); ++i)
    {
        keys_[i]->setVisible(i < count);
        if (i < count)
        {
            const char* name = bass ? bassStrings[i] : strings[i];
            keys_[i]->setButtonText(name);
            const int number = juce::jmin(bass ? 5 : 6, static_cast<int>(count - i)); // low A and B are one string
            keys_[i]->setTitle("String " + juce::String(number) + ", " + name);
        }
    }
    if (change)
    {
        picked_ = false;
        setString(1);
        setCents({});
    }
}

void TunerScreen::setString(int index)
{
    string_ = juce::jlimit(0, static_cast<int>(tuning().size()) - 1, index);
    for (std::size_t i = 0; i < keys_.size(); ++i)
    {
        keys_[i]->setToggleState(static_cast<int>(i) == string_, juce::dontSendNotification);
    }
    repaint();
}

void TunerScreen::setCents(std::optional<float> cents)
{
    if (cents != cents_)
    {
        cents_ = cents;
        repaint();
    }
}

void TunerScreen::hear(std::optional<float> hz, float seconds)
{
    if (!hz)
    {
        sinceNote_ += seconds;
        if (sinceNote_ > 1.5f) // a string fades before one is done reading
        {
            setCents({});
        }
        return;
    }
    const dsp::StringTuning nearest = dsp::nearestString(*hz, tuning());
    float cents = nearest.cents;
    if (picked_)
    {
        cents = dsp::centsBetween(*hz, tuning()[static_cast<std::size_t>(string_)]);
    }
    else if (nearest.string != string_)
    {
        setString(nearest.string);
        cents_.reset();
    }
    const bool steady = cents_ && sinceNote_ < 0.3f && std::abs(cents - *cents_) < 15.0f;
    setCents(steady ? *cents_ + (cents - *cents_) * 0.35f : cents);
    sinceNote_ = 0.0f;
}

juce::String TunerScreen::verdict() const
{
    if (!cents_)
    {
        return "Play a string";
    }
    const int cents = juce::roundToInt(*cents_);
    if (std::abs(cents) <= 2)
    {
        return "In tune";
    }
    return juce::String(std::abs(cents)) + (std::abs(cents) == 1 ? " cent" : " cents") +
           (cents < 0 ? " flat" : " sharp");
}

void TunerScreen::resized()
{
    for (std::size_t i = 0; i < keys_.size(); ++i)
    {
        keys_[i]->setBounds(scaleLeft + static_cast<int>(i) * 72, displayArea.getY() + 336, 68, 64);
    }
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
    g.setFont(font(Face::extraCondensed, 800, 420));
    const auto shown = static_cast<std::size_t>(string_);
    g.drawText(bass_ ? bassStrings[shown] : strings[shown], displayArea.getX() + 20, displayArea.getY(), 380,
               displayArea.getHeight(), juce::Justification::centred, false);
    g.setFont(font(Face::extraCondensed, 800, 60));
    g.drawText(verdict(), scaleLeft, displayArea.getY() + 90, scaleWidth, 70, juce::Justification::centredLeft, false);

    const auto at = [](float cents)
    { return static_cast<float>(scaleLeft) + 20.0f + (cents + 25.0f) / 50.0f * static_cast<float>(scaleWidth - 40); };
    const auto base = static_cast<float>(displayArea.getY() + 290);
    for (int i = 0; i <= 20; ++i)
    {
        g.fillRect(juce::Rectangle<float>(i == 10 ? 8.0f : 2.0f, i % 5 == 0 ? 56.0f : 34.0f)
                       .withCentre({at(static_cast<float>(i) * 2.5f - 25.0f), 0.0f})
                       .withBottomY(base));
    }
    if (cents_)
    {
        const bool good = std::abs(juce::roundToInt(*cents_)) <= 2;
        const float x = at(juce::jlimit(-25.0f, 25.0f, *cents_));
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
