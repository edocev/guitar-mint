#include "ui/MicDesk.h"

#include <cmath>

namespace rig::ui
{
namespace
{
const juce::Rectangle<int> signArea(26, 0, 1212, 104);
const juce::Rectangle<int> deskArea(26, 118, 1212, 340);
} // namespace

MicDesk::MicDesk(app::RigModel& model)
    : model_(model), mute_("Mute", Key::Style::raised, 26.0f), hear_("Hear myself", Key::Style::lamp, 17.0f)
{
    for (const app::MicSpec& spec : app::micSections())
    {
        Section section;
        section.spec = &spec;
        section.heading = std::make_unique<Key>(text(spec.name), Key::Style::heading, 27.0f);
        section.heading->setInk(colour::ink);
        section.heading->onClick = [this, id = spec.id] { model_.toggle(id); };
        if (spec.id != app::MicId::gain) // the input has a title but no switch
        {
            addAndMakeVisible(*section.heading);
        }
        for (std::size_t i = 0; i < spec.controls.size(); ++i)
        {
            auto fader = std::make_unique<Dial>(spec.controls[i], Dial::Style::fader);
            fader->setTitle(text(spec.name) + " " + text(spec.controls[i].name));
            fader->onTurn = [this, id = spec.id, i](float v) { model_.setValue(id, i, v); };
            fader->onGestureEdge = [this] { model_.endGesture(); };
            addChildComponent(*fader);
            section.faders.push_back(std::move(fader));
        }
        sections_.push_back(std::move(section));
    }
    mute_.onClick = [this]
    {
        if (onMute)
        {
            onMute();
        }
    };
    hear_.setClickingTogglesState(true);
    hear_.onClick = [this]
    {
        repaint();
        if (onHear)
        {
            onHear(hear_.getToggleState());
        }
    };
    addAndMakeVisible(ladder_);
    addAndMakeVisible(mute_);
    addAndMakeVisible(hear_);
    sync(false);
}

void MicDesk::sync(bool animate)
{
    for (const Section& section : sections_)
    {
        const bool on = model_.isOn(section.spec->id);
        section.heading->setToggleState(on, juce::dontSendNotification);
        for (std::size_t i = 0; i < section.faders.size(); ++i)
        {
            section.faders[i]->show(model_.value(section.spec->id, i), animate);
            section.faders[i]->setVisible(on);
        }
    }
    resized();
}

void MicDesk::setMuted(bool muted)
{
    muted_ = muted;
    mute_.setButtonText(muted ? "Unmute" : "Mute");
    mute_.setTitle(muted ? "Unmute" : "Mute");
    repaint(signArea.expanded(24));
}

void MicDesk::show(const Levels& levels)
{
    const float level = levels.live ? juce::jlimit(0.0f, 1.0f, levels.in) : 0.0f;
    ladder_.show(level);
    if (std::abs(level - glow_) > 0.02f && !muted_)
    {
        glow_ = level;
        repaint(signArea);
    }
}

void MicDesk::resized()
{
    // Faders share the room evenly, but a section is never narrower than its own title.
    std::vector<float> widths(sections_.size(), 0.0f);
    std::vector<bool> shares(sections_.size(), false);
    const auto parts = [this](std::size_t i) { return static_cast<float>(sections_[i].spec->controls.size()) + 0.35f; };
    for (std::size_t i = 0; i < sections_.size(); ++i)
    {
        widths[i] = static_cast<float>(sections_[i].heading->idealWidth() + 20);
        shares[i] = model_.isOn(sections_[i].spec->id);
    }
    float share = 0.0f;
    for (bool settled = false; !settled;) // each pass fixes at least one more section, so this ends
    {
        settled = true;
        float room = static_cast<float>(deskArea.getWidth() - 16);
        float total = 0.0f;
        for (std::size_t i = 0; i < sections_.size(); ++i)
        {
            room -= shares[i] ? 0.0f : widths[i];
            total += shares[i] ? parts(i) : 0.0f;
        }
        share = total > 0.0f ? room / total : 0.0f;
        for (std::size_t i = 0; i < sections_.size(); ++i)
        {
            if (shares[i] && share * parts(i) < widths[i])
            {
                shares[i] = false;
                settled = false;
            }
        }
    }
    auto x = static_cast<float>(deskArea.getX() + 8);
    for (std::size_t s = 0; s < sections_.size(); ++s)
    {
        Section& section = sections_[s];
        const float width = shares[s] ? share * parts(s) : widths[s];
        section.x = juce::roundToInt(x);
        const int inner = section.x + 8;
        section.heading->setBounds(inner, deskArea.getY() + 14, section.heading->idealWidth(), 34);
        const float cell = (width - 20.0f) / static_cast<float>(section.faders.size());
        for (std::size_t i = 0; i < section.faders.size(); ++i)
        {
            section.faders[i]->setBounds(juce::Rectangle<float>(x + 10.0f + cell * static_cast<float>(i),
                                                                static_cast<float>(deskArea.getY() + 64), cell, 256.0f)
                                             .toNearestInt());
        }
        if (section.spec->id == app::MicId::gain)
        {
            ladder_.setBounds(juce::roundToInt(x + width) - 24, deskArea.getY() + 110, 15, 196);
        }
        x += width;
    }
    mute_.setBounds(signArea.getRight() - 226, signArea.getY() + 18, 200, 72);
    hear_.setBounds(26, deskArea.getBottom() + 12, hear_.idealWidth(), 44);
    repaint();
}

void MicDesk::paint(juce::Graphics& g)
{
    sign_.draw(g, signArea.expanded(24), muted_ ? 1 : 0,
               [this](juce::Graphics& p)
               {
                   const juce::Rectangle<float> area = signArea.withZeroOrigin().translated(24, 24).toFloat();
                   shadow(p, rounded(area, 9.0f), 0.4f, 18, 12);
                   p.setColour(juce::Colour(0xff161918));
                   p.fillRoundedRectangle(area, 9.0f);
                   const juce::Rectangle<float> pane = area.reduced(5.0f);
                   p.setColour(muted_ ? colour::dirt : colour::live);
                   p.fillRoundedRectangle(pane, 5.0f);
                   p.setGradientFill(vertical(
                       pane, {{0.0, light(0.16f)}, {0.4, light(0.0f)}, {0.41, black(0.0f)}, {1.0, black(0.2f)}}));
                   p.fillRoundedRectangle(pane, 5.0f);
               });
    const juce::Rectangle<float> pane = signArea.toFloat().reduced(5.0f);
    if (!muted_ && glow_ > 0.0f)
    {
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(pane.toNearestInt());
        const juce::Colour glow = juce::Colour(0xff78f0aa).withAlpha(0.4f * glow_);
        g.setGradientFill(radial({pane.getX() + pane.getWidth() * 0.28f, pane.getCentreY()}, 520.0f,
                                 {{0.0, glow}, {1.0, glow.withAlpha(0.0f)}}));
        g.fillRect(pane);
    }
    signGlass_.draw(g, signArea, 0, [&](juce::Graphics& p) { glass(p, pane.withPosition(5.0f, 5.0f), 5.0f, 0.8f); });
    g.setColour(juce::Colours::white);
    g.setFont(font(Face::extraCondensed, 800, 60));
    g.drawText(sign(), signArea.withTrimmedLeft(30), juce::Justification::centredLeft, false);

    desk_.draw(g, deskArea.expanded(24), 0,
               [](juce::Graphics& p) { brushedPanel(p, deskArea.withZeroOrigin().translated(24, 24).toFloat()); });
    for (const Section& section : sections_)
    {
        if (section.spec->id == app::MicId::gain)
        {
            g.setColour(colour::ink);
            g.setFont(font(Face::extraCondensed, 800, 27));
            g.drawText(text(section.spec->name), section.x + 10, deskArea.getY() + 14, 120, 34,
                       juce::Justification::centredLeft, false);
            continue;
        }
        g.setColour(black(0.28f));
        g.fillRect(section.x, deskArea.getY() + 18, 1, deskArea.getHeight() - 34);
        g.setColour(light(0.6f));
        g.fillRect(section.x + 1, deskArea.getY() + 18, 1, deskArea.getHeight() - 34);
    }
    if (hear_.getToggleState())
    {
        g.setColour(colour::onBoard);
        g.setFont(font(Face::normal, 500, 16));
        g.drawText("Headphones only. Speakers will howl.", hear_.getRight() + 14, hear_.getY(), 500, hear_.getHeight(),
                   juce::Justification::centredLeft, false);
    }
}
} // namespace rig::ui
