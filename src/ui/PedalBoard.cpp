#include "ui/PedalBoard.h"

#include <algorithm>
#include <cmath>

namespace rig::ui
{
namespace
{
constexpr int side = 26;
constexpr int gap = 12;
constexpr int slotWidth = 44;
constexpr int pedalTop = 28;
constexpr int ampTop = pedalTop + PedalView::height + 24;

struct AmpStyle
{
    juce::Colour cabinet, trim, plateTop, plateBottom, plateInk, name;
    Dial::Paint dial;
};

const AmpStyle& styleOf(app::AmpLook look)
{
    using C = juce::Colour;
    static const std::array<AmpStyle, 5> styles{{
        {C(0xff2f6148),
         C(0xffd8b56a),
         C(0xfff4ebd3),
         C(0xffd9c89f),
         colour::ink,
         C(0xfffbf4df),
         {C(0xff3a322b), C(0xff120e0b), C(0xfffbe6ad), C(0xff7d5c22), C(0xfffbf4df), C(0xff0a0c0c), C(0xff221c17)}},
        {C(0xffd9c6a0),
         C(0xff6d4a34),
         C(0xff60453a),
         C(0xff38231b),
         C(0xfff8edd4),
         C(0xff33231a),
         {C(0xfffffaea), C(0xffb09f76), C(0xfffffaea), C(0xffc2b188), C(0xff5a2417), C(0xffa08f68), {}}},
        {C(0xff232628),
         C(0xff83898c),
         C(0xff4b5054),
         C(0xff2b2f32),
         C(0xfff4f5f1),
         C(0xfff4f5f1),
         {C(0xfffbfcfc), C(0xff6b7276), C(0xfffbfcfc), C(0xff858c90), C(0xffc22d14), C(0xff3d4245), {}}},
        {C(0xff33475a),
         C(0xffc9cfd1),
         C(0xffdfe2e0),
         C(0xffaeb4b2),
         colour::ink,
         C(0xfff2f5f6),
         {C(0xff3c4144), C(0xff0d0f10), C(0xff565c60), C(0xff1b1e20), C(0xfffbfbf5), C(0xff0a0c0c), {}}},
        {C(0xffb9bcb6), C(0x00000000), C(0x00000000), C(0x00000000), colour::ink, colour::ink, {}},
    }};
    return styles[static_cast<std::size_t>(look)];
}

void metalLink(juce::Graphics& g, juce::Rectangle<int> area, bool level)
{
    g.setColour(black(0.35f));
    g.fillRect(level ? area.translated(0, 4) : area.translated(3, 0));
    juce::ColourGradient metal =
        vertical(area.toFloat(),
                 {{0.0, juce::Colour(0xfff3f3ef)}, {0.45, juce::Colour(0xff8b908d)}, {1.0, juce::Colour(0xff4b504e)}});
    if (!level)
    {
        metal.point2 = area.toFloat().getTopRight();
    }
    g.setGradientFill(metal);
    g.fillRect(area);
}
} // namespace

// ---- Pedal ----------------------------------------------------------------------------------------------------------

PedalView::PedalView(app::RigModel& model, app::EffectId id)
    : model_(model), spec_(app::effect(id)), name_(text(spec_.name), Key::Style::handle, 41.0f),
      dots_("Options", Key::Style::dots), switch_(text(spec_.name))
{
    const juce::Colour ink = inkOn(spec_.family);
    setTitle(text(spec_.name));
    setFocusContainerType(FocusContainerType::focusContainer);
    for (std::size_t i = 0; i < spec_.controls.size(); ++i)
    {
        auto dial = std::make_unique<Dial>(spec_.controls[i], Dial::Style::knob);
        dial->setPaint({}, ink);
        dial->onTurn = [this, i](float v) { model_.setValue(spec_.id, i, v); };
        dial->onGestureEdge = [this] { model_.endGesture(); };
        addAndMakeVisible(*dial);
        dials_.push_back(std::move(dial));
    }
    name_.setInk(ink);
    name_.setTitle(text(spec_.name) + ", drag or use the arrow keys to move");
    name_.setTooltip(text(spec_.hint));
    dots_.setInk(ink);
    dots_.setTitle(text(spec_.name) + " options");
    switch_.onClick = [this] { model_.toggle(spec_.id); };
    addAndMakeVisible(name_);
    addAndMakeVisible(dots_);
    addAndMakeVisible(switch_);
}

void PedalView::sync(int number, bool animate)
{
    for (std::size_t i = 0; i < dials_.size(); ++i)
    {
        dials_[i]->show(model_.value(spec_.id, i), animate);
    }
    switch_.setToggleState(model_.isOn(spec_.id), juce::dontSendNotification);
    switch_.setNumber(number, inkOn(spec_.family));
}

void PedalView::setLifted(bool lifted)
{
    if (lifted != lifted_)
    {
        lifted_ = lifted;
        repaint();
    }
}

void PedalView::paint(juce::Graphics& g)
{
    picture_.draw(g, getLocalBounds(), lifted_ ? 1 : 0,
                  [this](juce::Graphics& p)
                  {
                      const juce::Rectangle<float> area = body().toFloat();
                      const juce::Path shape = rounded(area, 9.0f);
                      shadow(p, shape, lifted_ ? 0.55f : 0.45f, lifted_ ? 24 : 18, lifted_ ? 20 : 12);
                      shadow(p, shape, 0.35f, 4, 3);
                      p.setColour(paintOf(spec_.family));
                      p.fillPath(shape);
                      p.setGradientFill(vertical(
                          area, {{0.0, light(0.2f)}, {0.34, light(0.0f)}, {0.35, black(0.0f)}, {1.0, black(0.2f)}}));
                      p.fillPath(shape);
                      fillTexture(p, shape, Texture::grain, 0.08f);
                      bevel(p, area, 9.0f, 0.5f, 0.28f);
                  });
}

void PedalView::resized()
{
    const juce::Rectangle<int> inner = body().withTrimmedTop(14).withTrimmedBottom(12).reduced(12, 0);
    const int cell = (inner.getWidth() - 4) / 2;
    for (std::size_t i = 0; i < dials_.size(); ++i)
    {
        const int column = static_cast<int>(i % 2);
        const int row = static_cast<int>(i / 2);
        juce::Rectangle<int> place(inner.getX() + column * (cell + 4), inner.getY() + row * 96, cell, 92);
        if (i == 2)
        {
            place.setX(inner.getCentreX() - cell / 2);
        }
        dials_[i]->setBounds(place);
    }
    switch_.setBounds(inner.withTop(inner.getBottom() - 86).expanded(12, 0));
    const int dotsRoom = body().getWidth() < 160 ? 20 : 0;
    name_.setBounds(inner.withTop(inner.getBottom() - 86 - 9 - 40).withHeight(42).withTrimmedRight(dotsRoom));
    dots_.setBounds(body().getRight() - 34, name_.getBottom() - 14, 28, 22);
}

// ---- Amp ------------------------------------------------------------------------------------------------------------

namespace
{
constexpr int openFile = 100; // the menu entry below the list
}

AmpPanel::AmpPanel(app::RigModel& model)
    : model_(model), amp_("Amp", DropDown::Style::title, 39.0f),
      cabinet_("Speaker cabinet", DropDown::Style::display, 16.0f), switch_("Amp")
{
    setTitle("Amp");
    setFocusContainerType(FocusContainerType::focusContainer);
    amp_.onChange = [this]
    {
        const int id = amp_.getSelectedId();
        const auto own = static_cast<int>(app::amps().size());
        if (id == openFile || (id == own && captureFile_.isEmpty() && onOpenCapture))
        {
            sync(false); // shows the amp in use until a file is chosen
            if (onOpenCapture)
            {
                onOpenCapture();
            }
            return;
        }
        model_.selectAmp(static_cast<std::size_t>(id - 1));
    };
    cabinet_.onChange = [this]
    {
        const int id = cabinet_.getSelectedId();
        const auto own = static_cast<int>(app::cabinets().size());
        if (id == openFile || (id == own && cabinetFile_.isEmpty() && onOpenCabinet))
        {
            sync(false);
            if (onOpenCabinet)
            {
                onOpenCabinet();
            }
            return;
        }
        model_.selectCabinet(static_cast<std::size_t>(id - 1));
    };
    addAndMakeVisible(amp_);
    addAndMakeVisible(cabinet_);
    for (const app::AmpSpec& amp : app::amps())
    {
        for (const std::size_t i : amp.dials)
        {
            if (dials_.contains(i))
            {
                continue;
            }
            auto dial = std::make_unique<Dial>(app::ampControls()[i], Dial::Style::amp);
            dial->onTurn = [this, i](float v) { model_.setAmpValue(i, v); };
            dial->onGestureEdge = [this] { model_.endGesture(); };
            addChildComponent(*dial);
            dials_.emplace(i, std::move(dial));
        }
        for (const std::size_t i : amp.switches)
        {
            auto key = std::make_unique<Key>(text(app::ampControls()[i].name), Key::Style::lamp, 17.0f);
            key->onClick = [this, i]
            {
                model_.endGesture(); // every press is its own undo step
                model_.setAmpValue(i, model_.rig().ampValues[i] > 0.5f ? 0.0f : 1.0f);
                model_.endGesture();
            };
            addChildComponent(*key);
            options_.emplace(i, std::move(key));
        }
    }
    switch_.onClick = [this] { model_.toggleAmp(); };
    addAndMakeVisible(switch_);
    fillMenus();
}

void AmpPanel::showFiles(const juce::String& capture, const juce::String& cabinet)
{
    if (capture != captureFile_ || cabinet != cabinetFile_)
    {
        captureFile_ = capture;
        cabinetFile_ = cabinet;
        fillMenus();
        sync(false);
    }
}

void AmpPanel::fillMenus()
{
    amp_.clear(juce::dontSendNotification);
    cabinet_.clear(juce::dontSendNotification);
    for (std::size_t i = 0; i < app::amps().size(); ++i)
    {
        const bool own = i + 1 == app::amps().size() && captureFile_.isNotEmpty();
        amp_.addItem(own ? captureFile_ : text(app::amps()[i].name), static_cast<int>(i) + 1);
    }
    amp_.addSeparator();
    amp_.addItem("Open a capture file", openFile);
    for (std::size_t i = 0; i < app::cabinets().size(); ++i)
    {
        const bool own = i + 1 == app::cabinets().size() && cabinetFile_.isNotEmpty();
        cabinet_.addItem(own ? cabinetFile_ : text(app::cabinets()[i]), static_cast<int>(i) + 1);
    }
    cabinet_.addSeparator();
    cabinet_.addItem("Open a speaker recording", openFile);
}

void AmpPanel::sync(bool animate)
{
    const app::Rig& rig = model_.rig();
    look_ = app::amps()[rig.amp].look;
    const AmpStyle& style = styleOf(look_);
    amp_.setSelectedId(static_cast<int>(rig.amp) + 1, juce::dontSendNotification);
    amp_.setInk(style.name);
    cabinet_.setSelectedId(static_cast<int>(rig.cabinet) + 1, juce::dontSendNotification);
    const app::AmpSpec& spec = app::amps()[rig.amp];
    for (auto& [i, dial] : dials_)
    {
        dial->setVisible(std::ranges::find(spec.dials, i) != spec.dials.end());
        dial->show(rig.ampValues[i], animate);
        dial->setPaint(style.dial, style.plateInk);
    }
    for (auto& [i, key] : options_)
    {
        key->setVisible(std::ranges::find(spec.switches, i) != spec.switches.end());
        key->setToggleState(rig.ampValues[i] > 0.5f, juce::dontSendNotification);
    }
    resized(); // each amp arranges its own controls
    switch_.setToggleState(rig.ampOn, juce::dontSendNotification);
    switch_.setNumber(0, style.name);
    repaint();
}

void AmpPanel::setLevel(float level)
{
    if (std::abs(level - level_) > 0.01f)
    {
        level_ = level;
        repaint(window());
    }
}

juce::Rectangle<int> AmpPanel::window() const
{
    return {body().getRight() - 22 - 158, body().getY() + 14, 158, 78};
}

void AmpPanel::resized()
{
    const juce::Rectangle<int> area = body();
    amp_.setBounds(area.getX() + 20, area.getY() + 45, 240, 48);
    cabinet_.setBounds(area.getX() + 21, area.getY() + 110, 238, 40);
    const juce::Rectangle<int> plate(area.getX() + 279, area.getY() + 28, area.getWidth() - 480, 143);
    const app::AmpSpec& spec = app::amps()[model_.rig().amp];
    const auto count = static_cast<int>(spec.dials.size());
    const int room = plate.getWidth() - (spec.switches.empty() ? 28 : 28 + 96);
    const int size = juce::jmin(108, room / count);
    int x = plate.getX() + 14;
    for (const std::size_t i : spec.dials)
    {
        dials_.at(i)->setBounds(x, plate.getY() + 5 + (108 - size) / 2, size, size + 24);
        x += (room - size) / (count - 1);
    }
    int y = plate.getY() + 26;
    for (const std::size_t i : spec.switches)
    {
        options_.at(i)->setBounds(plate.getRight() - 14 - 88, y, 88, 40);
        y += 50;
    }
    switch_.setBounds(window().getX(), window().getBottom() + 10, 158, 86);
}

void AmpPanel::paint(juce::Graphics& g)
{
    const AmpStyle& style = styleOf(look_);
    const int key = static_cast<int>(look_);
    cabinetPicture_.draw(
        g, getLocalBounds(), key,
        [&](juce::Graphics& p)
        {
            const juce::Rectangle<float> area = body().toFloat();
            if (look_ == app::AmpLook::capture)
            {
                brushedPanel(p, area);
            }
            else
            {
                const juce::Path shape = rounded(area, 9.0f);
                shadow(p, shape, 0.45f, 22, 14);
                shadow(p, shape, 0.35f, 4, 3);
                p.setColour(style.cabinet);
                p.fillPath(shape);
                if (look_ == app::AmpLook::modern)
                {
                    p.setGradientFill(vertical(
                        area, {{0.0, light(0.17f)}, {0.3, light(0.0f)}, {0.31, black(0.0f)}, {1.0, black(0.3f)}}));
                    p.fillPath(shape);
                    fillTexture(p, shape, Texture::grain, 0.14f);
                }
                else
                {
                    fillTexture(p, shape, Texture::vinyl, 0.14f);
                }
                p.setColour(style.trim);
                p.drawRoundedRectangle(area.reduced(6.0f), 5.0f, 2.0f);
                bevel(p, area, 9.0f, 0.4f, 0.35f);

                const juce::Rectangle<float> plate(area.getX() + 279, area.getY() + 28, area.getWidth() - 480, 143);
                shadow(p, rounded(plate, 5.0f), 0.45f, 6, 3);
                p.setColour(black(0.55f));
                p.fillRoundedRectangle(plate.expanded(1.5f), 6.0f);
                p.setGradientFill(vertical(plate, {{0.0, style.plateTop}, {1.0, style.plateBottom}}));
                p.fillRoundedRectangle(plate, 5.0f);
                if (look_ == app::AmpLook::modern)
                {
                    fillTexture(p, rounded(plate, 5.0f), Texture::brushed, 0.1f);
                }
                bevel(p, plate, 5.0f, 0.4f, 0.0f);
            }
            const juce::Rectangle<float> frame = window().toFloat();
            p.setColour(style.trim.isTransparent() ? light(0.6f) : style.trim);
            p.fillRoundedRectangle(frame.expanded(4.5f), 9.0f);
            p.setColour(juce::Colour(0xff15181a));
            p.fillRoundedRectangle(frame.expanded(3.0f), 8.0f);
            p.setColour(juce::Colour(0xff0d0a08));
            p.fillRoundedRectangle(frame, 6.0f);
        });

    const auto valve = [](int n) { return 30.0f + 49.0f * static_cast<float>(n); };
    cold_.draw(g, window(), 0,
               [&](juce::Graphics& p)
               {
                   for (int n = 0; n < 3; ++n)
                   {
                       const float x = valve(n);
                       juce::Path bulb;
                       bulb.startNewSubPath(x - 13, 78);
                       bulb.lineTo(x - 13, 24);
                       bulb.cubicTo(x - 13, 12, x - 5, 7, x, 7);
                       bulb.cubicTo(x + 5, 7, x + 13, 12, x + 13, 24);
                       bulb.lineTo(x + 13, 78);
                       p.setColour(juce::Colour(0x12ffd9a8));
                       p.fillPath(bulb);
                       p.setColour(juce::Colour(0x80e8d9c4));
                       p.strokePath(bulb, juce::PathStrokeType(1.0f));
                       p.setColour(juce::Colour(0xff5d5650));
                       p.drawRect(juce::Rectangle<float>(x - 7, 32, 14, 50), 3.0f);
                       p.setColour(light(0.5f));
                       p.fillRect(x - 9, 18.0f, 1.5f, 38.0f);
                   }
               });
    if (model_.rig().ampOn)
    {
        hot_.draw(
            g, window(), 0,
            [&](juce::Graphics& p)
            {
                p.reduceClipRegion(rounded(window().withZeroOrigin().toFloat(), 6.0f));
                for (int n = 0; n < 3; ++n)
                {
                    const juce::Point<float> c(valve(n), 46.0f);
                    const juce::Colour heat(0xffff7a26);
                    p.setGradientFill(radial(
                        c, 38.0f,
                        {{0.0, juce::Colour(0x99ffb35a)}, {0.35, heat.withAlpha(0.45f)}, {1.0, heat.withAlpha(0.0f)}}));
                    p.fillEllipse(juce::Rectangle<float>(76, 76).withCentre(c));
                    juce::Path wire;
                    wire.startNewSubPath(c.x - 2.5f, 72);
                    wire.lineTo(c.x - 2.5f, 41);
                    wire.lineTo(c.x + 2.5f, 37);
                    wire.lineTo(c.x + 2.5f, 72);
                    p.setColour(juce::Colour(0xffffd08a));
                    p.strokePath(wire, juce::PathStrokeType(2.4f));
                }
            },
            0.5f + 0.5f * level_);
    }
    front_.draw(g, window(), key,
                [&](juce::Graphics& p)
                {
                    const juce::Rectangle<float> pane = window().withZeroOrigin().toFloat();
                    const juce::Graphics::ScopedSaveState saved(p);
                    p.reduceClipRegion(rounded(pane, 6.0f));
                    if (look_ == app::AmpLook::british)
                    {
                        for (int bar = 0; bar < 9; ++bar)
                        {
                            const float x = 13.0f + 17.0f * static_cast<float>(bar);
                            p.setColour(juce::Colour(0xff6f5522));
                            p.fillRect(x, 0.0f, 4.0f, pane.getHeight());
                            p.setColour(juce::Colour(0xffe9cd86));
                            p.fillRect(x + 1.0f, 0.0f, 1.5f, pane.getHeight());
                        }
                    }
                    else if (look_ == app::AmpLook::american)
                    {
                        p.setColour(juce::Colour(0x80d6be8c));
                        for (int wire = 0; wire < 46; ++wire)
                        {
                            const float x = -80.0f + 7.0f * static_cast<float>(wire);
                            p.drawLine(x, 0.0f, x + 78.0f, 78.0f, 1.2f);
                            p.drawLine(x + 78.0f, 0.0f, x, 78.0f, 1.2f);
                        }
                    }
                    else if (look_ == app::AmpLook::modern)
                    {
                        for (int slat = 0; slat < 6; ++slat)
                        {
                            const float y = 15.0f * static_cast<float>(slat);
                            p.setColour(juce::Colour(0xff2a2e30));
                            p.fillRect(0.0f, y, pane.getWidth(), 7.0f);
                            p.setColour(juce::Colour(0xff565c60));
                            p.fillRect(0.0f, y, pane.getWidth(), 1.0f);
                        }
                    }
                    else if (look_ == app::AmpLook::bass)
                    {
                        juce::Path sheet; // punched steel
                        sheet.addRectangle(pane);
                        for (int row = 0; row < 8; ++row)
                        {
                            for (int hole = 0; hole < 17; ++hole)
                            {
                                sheet.addEllipse(2.0f + 10.0f * static_cast<float>(hole) - (row % 2 == 0 ? 0.0f : 5.0f),
                                                 1.0f + 10.0f * static_cast<float>(row), 7.6f, 7.6f);
                            }
                        }
                        sheet.setUsingNonZeroWinding(false);
                        p.setColour(juce::Colour(0xff59636b));
                        p.fillPath(sheet);
                    }
                    glass(p, pane, 6.0f, 0.9f);
                });
}

// ---- Board ----------------------------------------------------------------------------------------------------------

PedalBoard::PedalBoard(app::RigModel& model)
    : model_(model), amp_(model), addBefore_("Add a pedal before the amp", Key::Style::add),
      addAfter_("Add a pedal after the amp", Key::Style::add)
{
    addBefore_.onClick = [this] { showAddMenu(app::Side::beforeAmp); };
    addAfter_.onClick = [this] { showAddMenu(app::Side::afterAmp); };
    addAndMakeVisible(amp_);
    addAndMakeVisible(addBefore_);
    addAndMakeVisible(addAfter_);
    sync(false);
}

PedalView* PedalBoard::pedal(app::EffectId id)
{
    const auto found = pedals_.find(id);
    return found == pedals_.end() ? nullptr : found->second.get();
}

void PedalBoard::sync(bool animate)
{
    const std::vector<app::EffectId> order = model_.order();
    std::erase_if(pedals_, [&](const auto& entry) { return std::ranges::find(order, entry.first) == order.end(); });
    int number = 0;
    for (const app::EffectId id : order)
    {
        auto& view = pedals_[id];
        if (!view)
        {
            view = std::make_unique<PedalView>(model_, id);
            view->handle().onNudge = [this, id](int direction) { model_.nudge(id, direction); };
            view->handle().onDrag = [this, id](const juce::MouseEvent& e)
            { dragTo(id, e.getEventRelativeTo(this).getPosition()); };
            view->handle().onDrop = [this] { drop(); };
            view->options().onClick = [this, id] { showOptions(id); };
            addAndMakeVisible(*view);
        }
        view->sync(++number, animate);
        view->setExplicitFocusOrder(number);
    }
    addBefore_.setExplicitFocusOrder(100);
    addAfter_.setExplicitFocusOrder(101);
    amp_.setExplicitFocusOrder(102);
    amp_.sync(animate);
    const Rows next{model_.rig().before, model_.rig().after};
    if (next != placed_ || targets_.size() != order.size())
    {
        placed_ = next;
        dragging_ = false;
        layout(animate);
    }
}

void PedalBoard::layout(bool animate)
{
    if (getWidth() == 0)
    {
        return;
    }
    const Rows& now = rows();
    const int total = static_cast<int>(now.before.size() + now.after.size());
    const bool canAdd = total < static_cast<int>(app::effectCount);
    const int slots = canAdd ? slotWidth + gap : 0;
    const int room = getWidth() - 2 * side - 34 - 2 * slots + 2 * gap;
    const int width = total == 0 ? 170 : juce::jmin(170, room / total - gap);
    const auto rowWidth = [&](std::size_t n)
    { return static_cast<int>(n) * (width + gap) + (canAdd ? slotWidth : -gap); };

    const int right = getWidth() - side;
    const int middle = side + (getWidth() - 2 * side + 34) / 2;
    afterX_ =
        juce::jmin(juce::jmax(middle, side + rowWidth(now.before.size()) + 34), right - rowWidth(now.after.size()));
    targets_.clear();
    const auto placeRow = [&](const std::vector<app::EffectId>& row, int x, Key& add)
    {
        for (const app::EffectId id : row)
        {
            targets_[id] = juce::Rectangle<int>(x, pedalTop, width, PedalView::height);
            x += width + gap;
        }
        add.setVisible(canAdd);
        add.setBounds(x, pedalTop, slotWidth, PedalView::height);
    };
    placeRow(now.before, side, addBefore_);
    placeRow(now.after, afterX_, addAfter_);

    juce::ComponentAnimator& animator = juce::Desktop::getInstance().getAnimator();
    for (auto& [id, view] : pedals_)
    {
        const juce::Rectangle<int> goal = targets_[id].expanded(PedalView::margin);
        if (dragging_ && id == dragged_)
        {
            continue; // follows the pointer
        }
        if (animate && !calm() && isShowing() && !view->getBounds().isEmpty())
        {
            animator.animateComponent(view.get(), goal, 1.0f, 160, false, 1.0, 0.0);
        }
        else
        {
            animator.cancelAnimation(view.get(), false);
            view->setBounds(goal);
        }
    }
    amp_.setBounds(
        juce::Rectangle<int>(side, ampTop, getWidth() - 2 * side, AmpPanel::height).expanded(AmpPanel::margin));
    repaint();
}

void PedalBoard::dragTo(app::EffectId id, juce::Point<int> where)
{
    PedalView* view = pedal(id);
    if (view == nullptr)
    {
        return;
    }
    if (!dragging_)
    {
        dragging_ = true;
        dragged_ = id;
        preview_ = placed_;
        view->setLifted(true);
        view->toFront(false);
        juce::Desktop::getInstance().getAnimator().cancelAnimation(view, false);
    }
    view->setTopLeftPosition(juce::jlimit(0, getWidth() - view->getWidth(), where.x - view->getWidth() / 2),
                             pedalTop - PedalView::margin - 14);
    Rows next = placed_;
    std::erase(next.before, id);
    std::erase(next.after, id);
    // Everything whose centre is left of the pointer stays left of the pedal.
    const auto countLeft = [&](const std::vector<app::EffectId>& row)
    {
        return std::ranges::count_if(row,
                                     [&](app::EffectId other) { return targets_.at(other).getCentreX() < where.x; });
    };
    auto& row = where.x < afterX_ - 17 ? next.before : next.after;
    row.insert(row.begin() + countLeft(row), id);
    if (next != preview_)
    {
        preview_ = std::move(next);
        layout(true);
    }
}

void PedalBoard::drop()
{
    if (!dragging_)
    {
        return;
    }
    const app::EffectId id = dragged_;
    const Rows result = preview_;
    dragging_ = false;
    if (PedalView* view = pedal(id))
    {
        view->setLifted(false);
    }
    const auto inBefore = std::ranges::find(result.before, id);
    const bool before = inBefore != result.before.end();
    const auto index =
        before ? inBefore - result.before.begin() : std::ranges::find(result.after, id) - result.after.begin();
    model_.place(id, before ? app::Side::beforeAmp : app::Side::afterAmp, static_cast<std::size_t>(index));
    layout(true); // also settles a pedal dropped back where it was
}

void PedalBoard::showOptions(app::EffectId id)
{
    PedalView* view = pedal(id);
    if (view == nullptr)
    {
        return;
    }
    juce::PopupMenu menu;
    menu.addItem("Move left", [this, id] { model_.nudge(id, -1); });
    menu.addItem("Move right", [this, id] { model_.nudge(id, 1); });
    menu.addItem("Remove", [this, id] { model_.remove(id); });
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(view->options()).withDeletionCheck(*this));
}

void PedalBoard::showAddMenu(app::Side where)
{
    juce::PopupMenu menu;
    for (const app::EffectId id : model_.available())
    {
        juce::PopupMenu::Item item(text(app::effect(id).name));
        item.shortcutKeyDescription = text(app::effect(id).hint);
        item.action = [this, id, where] { model_.add(id, where); };
        menu.addItem(item);
    }
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(addKey(where)).withDeletionCheck(*this));
}

void PedalBoard::show(const Levels& levels, float seconds)
{
    amp_.setLevel(levels.live ? juce::jlimit(0.0f, 1.0f, levels.in) : 0.0f);
    // Lamps show what the pedal is doing, at most 3 flashes a second. Without sound they simply show "on".
    for (auto& [id, view] : pedals_)
    {
        float brightness = 1.0f;
        if (levels.live && !calm())
        {
            double& cycle = phase_[static_cast<std::size_t>(id)];
            const auto phase = [&](double hz)
            { return cycle = std::fmod(cycle + static_cast<double>(seconds) * juce::jmin(3.0, hz), 1.0); };
            const double first = static_cast<double>(model_.value(id, 0));
            switch (id)
            {
            case app::EffectId::echo:
                brightness = phase(1000.0 / first) < 0.22 ? 1.0f : 0.15f;
                break;
            case app::EffectId::chorus:
            case app::EffectId::phaser:
                brightness =
                    0.55f + 0.45f * static_cast<float>(std::sin(phase(first) * juce::MathConstants<double>::twoPi));
                break;
            case app::EffectId::gate:
                brightness = levels.in > 0.12f ? 1.0f : 0.15f;
                break;
            case app::EffectId::wah:
            case app::EffectId::drive:
            case app::EffectId::fuzz:
            case app::EffectId::reverb:
                brightness = 0.35f + 0.65f * juce::jmin(1.0f, levels.in * 1.4f);
                break;
            }
        }
        view->setLamp(brightness);
    }
}

void PedalBoard::paint(juce::Graphics& g)
{
    g.setColour(colour::onBoard);
    g.setFont(font(Face::normal, 600, 16));
    g.drawText("Before the amp", side, 0, 300, 20, juce::Justification::centredLeft, false);
    g.drawText("After the amp", afterX_, 0, 300, 20, juce::Justification::centredLeft, false);

    const Rows& now = rows();
    const auto links = [&](const std::vector<app::EffectId>& row)
    {
        for (std::size_t i = 1; i < row.size(); ++i)
        {
            metalLink(g, {targets_.at(row[i]).getX() - gap, pedalTop + 172, gap, 11}, true);
        }
    };
    links(now.before);
    links(now.after);
    const int in =
        now.before.empty() ? addBefore_.getBounds().getCentreX() : targets_.at(now.before.back()).getCentreX();
    const int out =
        now.after.empty() ? addAfter_.getBounds().getCentreX() : targets_.at(now.after.front()).getCentreX();
    for (const int x : {in, out})
    {
        metalLink(g, {x - 5, pedalTop + PedalView::height - 4, 11, 30}, false);
    }
}
} // namespace rig::ui
