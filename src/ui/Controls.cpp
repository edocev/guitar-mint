#include "ui/Controls.h"

#include <array>
#include <cmath>

namespace rig::ui
{
namespace
{
constexpr float pi = juce::MathConstants<float>::pi;
bool calmNow = false;

/// A point on a control's 270 degree arc.
juce::Point<float> onArc(juce::Point<float> centre, float proportion, float radius)
{
    const float angle = (-135.0f + 270.0f * proportion) * pi / 180.0f;
    return centre.getPointOnCircumference(radius, angle);
}

juce::Rectangle<float> disc(juce::Point<float> centre, float radius)
{
    return juce::Rectangle<float>(2 * radius, 2 * radius).withCentre(centre);
}

void arrow(const juce::Graphics& g, juce::Point<float> centre, float width)
{
    juce::Path path;
    path.startNewSubPath(centre.translated(-width / 2, -width / 4));
    path.lineTo(centre.translated(0, width / 4));
    path.lineTo(centre.translated(width / 2, -width / 4));
    g.strokePath(path, juce::PathStrokeType(2.0f));
}
} // namespace

float meterLevel(float peak) noexcept
{
    if (!(peak > 0.01f)) // also catches NaN
    {
        return 0.0f;
    }
    const float db = 20.0f * std::log10(peak);
    const float level = db < -10.0f  ? (db + 40.0f) * 0.02f
                        : db < -3.0f ? 0.6f + (db + 10.0f) * 0.2f / 7.0f
                                     : 0.8f + (db + 3.0f) * 0.2f / 3.0f;
    return juce::jlimit(0.0f, 1.0f, level);
}

bool calm()
{
    return calmNow;
}
void setCalm(bool shouldBeCalm)
{
    calmNow = shouldBeCalm;
}

// ---- Dial -----------------------------------------------------------------------------------------------------------

Dial::Dial(const app::ControlSpec& spec, Style style) : spec_(spec), style_(style)
{
    const juce::String name = text(spec.name);
    setName(name);
    setTitle(name);
    setSliderStyle(RotaryVerticalDrag);
    setTextBoxStyle(NoTextBox, false, 0, 0);
    setRange(static_cast<double>(spec.low), static_cast<double>(spec.high));
    setMouseDragSensitivity(style == Style::fader ? 180 : 167);
    setDoubleClickReturnValue(true, static_cast<double>(spec.initial));
    setWantsKeyboardFocus(true);
    setRepaintsOnMouseActivity(true);
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    onValueChange = [this]
    {
        motor_.stopTimer();
        shown_ = getValue();
        if (onTurn)
        {
            onTurn(static_cast<float>(getValue()));
        }
    };
    onDragStart = onDragEnd = [this]
    {
        if (onGestureEdge)
        {
            onGestureEdge();
        }
    };
}

void Dial::setPaint(const Paint& paint, juce::Colour ink)
{
    paint_ = paint;
    ink_ = ringColour = ink;
    ++look_;
    repaint();
}

juce::String Dial::getTextFromValue(double value)
{
    return text(app::valueText(spec_, static_cast<float>(value)));
}

void Dial::show(float value, bool animate)
{
    if (juce::exactlyEqual(static_cast<float>(getValue()), value))
    {
        return; // already there, or on the way
    }
    setValue(static_cast<double>(value), juce::dontSendNotification);
    if (animate && !calm() && isShowing())
    {
        motor_.from = shown_;
        motor_.start = juce::Time::getMillisecondCounterHiRes();
        motor_.startTimerHz(60);
    }
    else
    {
        motor_.stopTimer();
        shown_ = getValue();
    }
    repaint();
}

void Dial::turnMotor()
{
    const double x = juce::jmin(1.0, (juce::Time::getMillisecondCounterHiRes() - motor_.start) / 420.0);
    const double left = 1.0 - x;
    shown_ = motor_.from + (getValue() - motor_.from) * (1.0 - left * left * left);
    if (x >= 1.0)
    {
        motor_.stopTimer();
    }
    repaint();
}

void Dial::paint(juce::Graphics& g)
{
    const auto proportion = static_cast<float>(valueToProportionOfLength(shown_));
    if (style_ == Style::fader)
    {
        paintFader(g, proportion);
    }
    else
    {
        paintRotary(g, proportion);
    }
}

void Dial::paintRotary(juce::Graphics& g, float proportion)
{
    const bool amp = style_ == Style::amp;
    const juce::Rectangle<int> area = getLocalBounds();
    const float size =
        amp ? juce::jmin(108.0f, static_cast<float>(getWidth())) : juce::jmin(56.0f, static_cast<float>(getWidth()));
    const float unit = size / 100.0f; // the drawing is designed on a 100 unit square
    const juce::Point<float> centre(static_cast<float>(getWidth()) / 2.0f, size / 2.0f + (amp ? 8.0f : 0.0f));
    const float radius = unit * (amp ? 0.92f : 1.0f);

    body_.draw(g, area, look_,
               [&](juce::Graphics& b)
               {
                   b.setColour(ink_);
                   if (amp)
                   {
                       b.setFont(font(Face::condensed, 600, juce::jmax(12.0f, 14.0f * unit)));
                       for (int n = 0; n <= 10; ++n)
                       {
                           if (size < 100.0f && n % 5 != 0) // small dials stand close together
                           {
                               const float at = static_cast<float>(n) / 10.0f;
                               b.drawLine({onArc(centre, at, 40.0f * unit), onArc(centre, at, 46.0f * unit)}, 1.5f);
                               continue;
                           }
                           b.drawText(juce::String(n),
                                      disc(onArc(centre, static_cast<float>(n) / 10.0f, 47.0f * unit), 12.0f),
                                      juce::Justification::centred, false);
                       }
                   }
                   else
                   {
                       for (const float at : {0.0f, 0.5f, 1.0f})
                       {
                           b.drawLine({onArc(centre, at, 42.0f * unit), onArc(centre, at, 50.0f * unit)}, 4.0f * unit);
                       }
                   }
                   b.setGradientFill(radial(centre.translated(0, 9.0f * radius), 40.0f * radius,
                                            {{0.0, black(0.5f)}, {0.75, black(0.45f)}, {1.0, black(0.0f)}}));
                   b.fillEllipse(disc(centre.translated(0, 9.0f * radius), 40.0f * radius));
                   b.setGradientFill(vertical(disc(centre, 35.0f * radius),
                                              {{0.0, paint_.skirtTop},
                                               {0.5, paint_.skirtTop.interpolatedWith(paint_.skirtBottom, 0.65f)},
                                               {1.0, paint_.skirtBottom}}));
                   b.fillEllipse(disc(centre, 35.0f * radius));
               });

    const float angle = (-135.0f + 270.0f * proportion) * pi / 180.0f;
    {
        juce::Path ring;
        ring.addEllipse(disc(centre, 33.0f * radius));
        const std::array dashes{3.2f * radius, 3.7f * radius};
        juce::Path ridges;
        juce::PathStrokeType(5.0f * radius).createDashedStroke(ridges, ring, dashes.data(), 2);
        g.setColour(paint_.ridge.withAlpha(0.75f));
        g.fillPath(ridges, juce::AffineTransform::rotation(angle, centre.x, centre.y));
    }
    cap_.draw(g, area, look_,
              [&](juce::Graphics& c)
              {
                  c.setGradientFill(vertical(disc(centre, 26.0f * radius),
                                             {{0.0, paint_.capTop},
                                              {0.5, paint_.capTop.interpolatedWith(paint_.capBottom, 0.6f)},
                                              {1.0, paint_.capBottom}}));
                  c.fillEllipse(disc(centre, 26.0f * radius));
                  juce::Path shine;
                  shine.addCentredArc(centre.x, centre.y, 25.5f * radius, 25.5f * radius, 0.0f, -0.8f, 0.8f, true);
                  c.setColour(light(0.45f));
                  c.strokePath(shine, juce::PathStrokeType(1.5f * radius));
              });
    const auto pointer = [&](float from, juce::Colour c)
    {
        juce::Path line;
        line.startNewSubPath(centre.translated(0, -from * radius));
        line.lineTo(centre.translated(0, -9.0f * radius));
        g.setColour(c);
        g.strokePath(line,
                     juce::PathStrokeType(5.5f * radius, juce::PathStrokeType::curved, juce::PathStrokeType::rounded),
                     juce::AffineTransform::rotation(angle, centre.x, centre.y));
    };
    pointer(33.0f, paint_.pointer);
    if (!paint_.tip.isTransparent())
    {
        pointer(25.0f, paint_.tip);
    }
    paintWords(g, getLocalBounds().toFloat().withTop(size + (amp ? 1.0f : 2.0f)), amp ? 18.0f : 15.0f);
}

void Dial::paintWords(juce::Graphics& g, juce::Rectangle<float> area, float size)
{
    g.setColour(ink_);
    const auto line = [&](const juce::String& words, float weight)
    {
        g.setFont(fittingFont(Face::condensed, weight, size, words, static_cast<float>(getWidth())));
        g.drawText(words, area.removeFromTop(size + 3.0f), juce::Justification::centred, false);
    };
    const bool plainNumber = spec_.unit.empty() && style_ != Style::fader;
    if (plainNumber && (isMouseOverOrDragging() || ringVisible()))
    {
        line(getTextFromValue(getValue()), 700);
        return;
    }
    line(getName(), 600);
    if (!plainNumber)
    {
        line(getTextFromValue(getValue()), 500);
    }
}

void Dial::paintFader(juce::Graphics& g, float proportion)
{
    const float middle = static_cast<float>(getWidth()) / 2.0f;
    constexpr float top = 38.0f; // below the words
    body_.draw(g, getLocalBounds(), look_,
               [&](juce::Graphics& b)
               {
                   for (int n = 0; n <= 10; ++n)
                   {
                       const bool main = n % 5 == 0;
                       const float y = top + 17.0f + static_cast<float>(n) * 18.0f;
                       b.setColour(ink_.withAlpha(main ? 0.8f : 0.45f));
                       b.drawLine(middle - (main ? 20.0f : 15.0f), y, middle + (main ? 20.0f : 15.0f), y,
                                  main ? 2.0f : 1.0f);
                   }
                   b.setColour(light(0.7f));
                   b.fillRoundedRectangle(middle - 2.5f, top + 6.0f, 7.0f, 200.0f, 3.5f);
                   b.setColour(juce::Colour(0xff111413));
                   b.fillRoundedRectangle(middle - 3.5f, top + 5.0f, 7.0f, 202.0f, 3.5f);
               });
    const float y = top + 197.0f - proportion * 180.0f;
    cap_.draw(g, juce::Rectangle<int>(48, 52).withCentre({juce::roundToInt(middle), juce::roundToInt(y)}), look_,
              [](juce::Graphics& c)
              {
                  const juce::Rectangle<float> face(6.0f, 10.0f, 36.0f, 32.0f);
                  shadow(c, rounded(face, 3.0f), 0.5f, 6, 5);
                  c.setGradientFill(vertical(face, {{0.0, juce::Colour(0xff6a706f)},
                                                    {0.42, juce::Colour(0xff2e3332)},
                                                    {0.58, juce::Colour(0xff1b1e1e)},
                                                    {1.0, juce::Colour(0xff3d4241)}}));
                  c.fillRoundedRectangle(face, 3.0f);
                  c.setColour(black(0.5f));
                  c.fillRect(8.0f, 17.5f, 32.0f, 1.0f);
                  c.fillRect(8.0f, 33.5f, 32.0f, 1.0f);
                  c.setColour(juce::Colour(0xfffbfbf5));
                  c.fillRect(6.0f, 24.5f, 36.0f, 3.0f);
              });
    paintWords(g, getLocalBounds().toFloat(), 15.0f);
}

// ---- Footswitch -----------------------------------------------------------------------------------------------------

Footswitch::Footswitch(const juce::String& name) : Focusable(name)
{
    setTitle(name);
    setToggleable(true);
    setTriggeredOnMouseDown(true);
    setWantsKeyboardFocus(true);
}

void Footswitch::setNumber(int number, juce::Colour ink)
{
    number_ = number;
    ink_ = ringColour = ink;
    setTooltip(number > 0 ? "Press " + juce::String(number) + " to switch" : juce::String());
    repaint();
}

void Footswitch::setLamp(float brightness)
{
    if (std::abs(brightness - lamp_) > 0.02f)
    {
        lamp_ = brightness;
        if (getToggleState())
        {
            repaint(lampArea());
        }
    }
}

void Footswitch::press()
{
    setState(buttonDown);
    if (onClick)
    {
        onClick();
    }
}
void Footswitch::release()
{
    setState(buttonNormal);
}

juce::Rectangle<int> Footswitch::switchArea() const
{
    const int size = juce::jmin(86, getHeight(), getWidth() - 60);
    return juce::Rectangle<int>(size, size).withCentre(getLocalBounds().getCentre());
}

juce::Rectangle<int> Footswitch::lampArea() const
{
    return juce::Rectangle<int>(56, 56).withCentre({juce::jmax(14, switchArea().getX() / 2), getHeight() / 2});
}

void Footswitch::paintButton(juce::Graphics& g, bool, bool down)
{
    const juce::Rectangle<int> area = switchArea();
    const float r = static_cast<float>(area.getWidth()) / 86.0f;
    lamp(g, lampArea().toFloat().getCentre(), 8.5f, getToggleState() ? juce::jmax(0.05f, lamp_) : 0.0f, true);

    const juce::Rectangle<int> padded = area.expanded(6); // room for the shadow
    const juce::Point<float> c = padded.withZeroOrigin().toFloat().getCentre();
    const auto metal =
        [](juce::Graphics& p, juce::Rectangle<float> a, juce::uint32 top, juce::uint32 mid, juce::uint32 low)
    { p.setGradientFill(vertical(a, {{0.0, juce::Colour(top)}, {0.5, juce::Colour(mid)}, {1.0, juce::Colour(low)}})); };
    nut_.draw(g, padded, 0,
              [&](juce::Graphics& p)
              {
                  juce::Path hex;
                  hex.addPolygon(c, 6, 42.0f * r, pi / 2.0f);
                  shadow(p, hex, 0.55f, 6, 5);
                  metal(p, disc(c, 37.0f * r), 0xffe9ebe7, 0xff9a9f9b, 0xff5a5f5c);
                  p.fillPath(hex);
                  p.setColour(juce::Colour(0xff3f4441));
                  p.strokePath(hex, juce::PathStrokeType(1.0f));
                  metal(p, disc(c, 33.0f * r), 0xfffdfdfb, 0xffa4a9a5, 0xff4c514e);
                  p.fillEllipse(disc(c, 33.0f * r));
                  p.setColour(juce::Colour(0xff202422));
                  p.fillEllipse(disc(c, 30.0f * r));
              });
    const auto cap = [&](juce::Graphics& p, bool pressed)
    {
        const float s = r * (pressed ? 0.925f : 1.0f);
        const juce::Point<float> m = c.translated(0, pressed ? 2.0f * r : 0.0f);
        if (!pressed)
        {
            p.setColour(black(0.55f));
            p.fillEllipse(disc(m.translated(0, 4.0f * s), 27.5f * s));
        }
        metal(p, disc(m, 27.0f * s), 0xfffdfdfb, 0xffa4a9a5, 0xff4c514e);
        p.fillEllipse(disc(m, 27.0f * s));
        p.setGradientFill(radial(m.translated(0, -10.0f * s), 38.0f * s,
                                 {{0.0, juce::Colours::white},
                                  {0.3, juce::Colour(0xffd9dcd8)},
                                  {0.68, juce::Colour(0xff939995)},
                                  {1.0, juce::Colour(0xff606662)}}));
        p.fillEllipse(disc(m, 23.5f * s));
        p.setColour(black(0.22f));
        p.drawEllipse(disc(m, 23.5f * s), 1.0f);
        juce::Path shine;
        shine.startNewSubPath(m.translated(-16.0f * s, -8.0f * s));
        shine.quadraticTo(m.translated(0, -28.0f * s), m.translated(16.0f * s, -8.0f * s));
        shine.quadraticTo(m.translated(0, -15.0f * s), m.translated(-16.0f * s, -8.0f * s));
        p.setColour(light(0.7f));
        p.fillPath(shine);
        if (pressed)
        {
            p.setColour(black(0.2f));
            p.fillEllipse(disc(m, 27.0f * s));
        }
    };
    (down ? down_ : up_).draw(g, padded, 0, [&](juce::Graphics& p) { cap(p, down); });

    if (number_ > 0)
    {
        g.setColour(ink_);
        g.setFont(font(Face::condensed, 700, 18));
        g.drawText(juce::String(number_), getLocalBounds().withLeft(area.getRight()), juce::Justification::centred,
                   false);
    }
}

// ---- Key ------------------------------------------------------------------------------------------------------------

Key::Key(const juce::String& words, Style style, float size) : Focusable(words), style_(style), size_(size)
{
    setTitle(words);
    setButtonText(words);
    setWantsKeyboardFocus(true);
    setToggleable(style == Style::lamp || style == Style::heading || style == Style::plain);
    if (style == Style::handle)
    {
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }
}

void Key::setInk(juce::Colour ink)
{
    ink_ = ringColour = ink;
    repaint();
}

juce::Font Key::words() const
{
    switch (style_)
    {
    case Style::handle:
    case Style::heading:
        return font(Face::extraCondensed, 800, size_);
    case Style::raised:
    case Style::lamp:
        return font(Face::condensed, 700, size_);
    case Style::plain:
    case Style::add:
    case Style::dots:
        break;
    }
    return size_ > 20.0f ? font(Face::condensed, 700, size_) : font(Face::normal, 600, size_);
}

int Key::idealWidth() const
{
    const int lampRoom = style_ == Style::lamp || style_ == Style::heading ? 26 : 0;
    const int margin = style_ == Style::heading ? 6 : style_ == Style::lamp ? 22 : 40;
    return juce::roundToInt(juce::GlyphArrangement::getStringWidth(words(), getButtonText())) + lampRoom + margin;
}

void Key::paintButton(juce::Graphics& g, bool over, bool down)
{
    const juce::Rectangle<float> area = getLocalBounds().toFloat();
    const juce::Colour keyTop(0xfff2f3ee);
    const juce::Colour keyBottom(0xffc6c9c2);
    g.setFont(words());
    switch (style_)
    {
    case Style::plain:
        if (getToggleState())
        {
            const juce::Rectangle<float> face = area.reduced(2.0f, 3.0f);
            shadow(g, rounded(face, 3.0f), 0.45f, 4, 2);
            g.setGradientFill(vertical(face, {{0.0, keyTop}, {1.0, keyBottom}}));
            g.fillRoundedRectangle(face, 3.0f);
        }
        else if (over)
        {
            g.setColour(light(0.1f));
            g.fillRoundedRectangle(area.reduced(2.0f, 3.0f), 3.0f);
        }
        g.setColour(getToggleState() ? colour::ink : ink_);
        g.drawText(getButtonText(), area, juce::Justification::centred, false);
        break;
    case Style::raised:
    {
        const bool lit = getToggleState();
        raisedKey(g, area.reduced(3.0f, 2.0f), down || lit,
                  lit    ? juce::Colour(0xffff6a50)
                  : over ? juce::Colours::white
                         : keyTop,
                  lit ? juce::Colour(0xffc5341c) : keyBottom);
        g.setColour(lit ? juce::Colours::white : colour::ink);
        g.drawText(getButtonText(), area.translated(0, down || lit ? 1.0f : -2.0f), juce::Justification::centred,
                   false);
        break;
    }
    case Style::lamp:
    {
        const bool lit = getToggleState();
        const juce::Rectangle<float> face = area.reduced(3.0f, 3.0f);
        if (lit)
        {
            g.setGradientFill(vertical(face, {{0.0, juce::Colour(0xff1c1f1e)}, {1.0, juce::Colour(0xff353a38)}}));
            g.fillRoundedRectangle(face, 5.0f);
        }
        else
        {
            raisedKey(g, face.withTrimmedTop(-1.0f), down, keyTop, keyBottom);
        }
        lamp(g, {face.getX() + 16.0f, face.getCentreY() - (lit ? 0.0f : 2.0f)}, 5.0f, lit ? 1.0f : 0.0f, false);
        g.setColour(lit ? colour::white : colour::ink);
        g.drawText(getButtonText(), face.withTrimmedLeft(30.0f).translated(0, lit ? 0.0f : -2.0f),
                   juce::Justification::centredLeft, false);
        break;
    }
    case Style::heading:
        if (over)
        {
            g.setColour(black(0.08f));
            g.fillRoundedRectangle(area, 3.0f);
        }
        lamp(g, {11.0f, area.getCentreY()}, 7.0f, getToggleState() ? 1.0f : 0.0f, false);
        g.setColour(ink_);
        g.drawText(getButtonText(), area.withTrimmedLeft(26.0f), juce::Justification::centredLeft, false);
        break;
    case Style::add:
    {
        const juce::Rectangle<float> face = area.reduced(1.0f);
        if (over)
        {
            g.setColour(light(0.08f));
            g.fillRoundedRectangle(face, 9.0f);
        }
        const std::array dashes{6.0f, 5.0f};
        juce::Path dashed;
        juce::PathStrokeType(2.0f).createDashedStroke(dashed, rounded(face, 9.0f), dashes.data(), 2);
        g.setColour(juce::Colour(0xff7f8683));
        g.fillPath(dashed);
        g.setColour(ink_);
        g.fillRect(juce::Rectangle<float>(13, 2.5f).withCentre(area.getCentre()));
        g.fillRect(juce::Rectangle<float>(2.5f, 13).withCentre(area.getCentre()));
        break;
    }
    case Style::dots:
        g.setColour(ink_.withMultipliedAlpha(over ? 1.0f : 0.9f));
        for (const float x : {-6.0f, 0.0f, 6.0f})
        {
            g.fillEllipse(disc(area.getCentre().translated(x, 0), 1.9f));
        }
        break;
    case Style::handle:
        g.setColour(ink_);
        g.setFont(fittingFont(Face::extraCondensed, 800, size_, getButtonText(), area.getWidth()));
        g.drawText(getButtonText(), area, juce::Justification::bottomLeft, false);
        break;
    }
}

bool Key::keyPressed(const juce::KeyPress& key)
{
    if (style_ == Style::handle && onNudge && (key == juce::KeyPress::leftKey || key == juce::KeyPress::rightKey))
    {
        onNudge(key == juce::KeyPress::leftKey ? -1 : 1);
        return true;
    }
    return Focusable::keyPressed(key);
}

void Key::mouseDown(const juce::MouseEvent& e)
{
    Focusable::mouseDown(e);
}
void Key::mouseDrag(const juce::MouseEvent& e)
{
    if (style_ == Style::handle)
    {
        if (onDrag && e.getDistanceFromDragStart() > 6)
        {
            onDrag(e);
        }
        return;
    }
    Focusable::mouseDrag(e);
}
void Key::mouseUp(const juce::MouseEvent& e)
{
    Focusable::mouseUp(e);
    if (style_ == Style::handle && onDrop)
    {
        onDrop();
    }
}

// ---- DropDown -------------------------------------------------------------------------------------------------------

DropDown::DropDown(const juce::String& name, Style style, float size) : Focusable(name), style_(style), size_(size)
{
    setTitle(name);
    setWantsKeyboardFocus(true);
    setRepaintsOnMouseActivity(true);
}
DropDown::~DropDown() = default;

void DropDown::setInk(juce::Colour ink)
{
    ink_ = ringColour = ink;
    repaint();
}

void DropDown::resized()
{
    ComboBox::resized();
    for (juce::Component* child : getChildren())
    {
        child->setVisible(false); // the text is painted here instead
    }
}

void DropDown::paint(juce::Graphics& g)
{
    const juce::Rectangle<float> area = getLocalBounds().toFloat();
    const float alpha = isEnabled() ? 1.0f : 0.5f;
    if (style_ == Style::display)
    {
        const juce::Rectangle<float> face = area.reduced(1.0f);
        g.setColour(juce::Colour(isMouseOver(true) ? 0xff282d2b : 0xff1b1e1d));
        g.fillRoundedRectangle(face, 3.0f);
        g.setGradientFill(
            vertical(face, {{0.0, light(0.17f)}, {0.48, light(0.05f)}, {0.49, light(0.0f)}, {1.0, light(0.0f)}}));
        g.fillRoundedRectangle(face, 3.0f);
        g.setColour(juce::Colour(0xff6d7471));
        g.drawRoundedRectangle(face, 3.0f, 1.5f);
    }
    g.setColour(ink_.withMultipliedAlpha(alpha));
    const bool title = style_ == Style::title;
    const juce::Rectangle<float> words = area.withTrimmedLeft(title ? 2.0f : 14.0f).withTrimmedRight(30.0f);
    const Face face = title ? Face::extraCondensed : size_ > 18.0f ? Face::condensed : Face::normal;
    g.setFont(fittingFont(face, title ? 800.0f : size_ > 18.0f ? 700.0f : 600.0f, size_, getText(), words.getWidth()));
    g.drawText(getText(), words, juce::Justification::centredLeft, false);
    arrow(g, {area.getRight() - (title ? 12.0f : 19.0f), area.getCentreY()}, title ? 13.0f : 10.0f);
}

// ---- Meters ---------------------------------------------------------------------------------------------------------

NeedleMeter::NeedleMeter(const juce::String& label) : label_(label)
{
    setTitle(label + "put level");
    setInterceptsMouseClicks(false, false);
}

void NeedleMeter::show(float level, float seconds)
{
    const float goal = juce::jlimit(0.0f, 1.0f, std::isfinite(level) ? level : 0.0f);
    needle_ += (goal - needle_) * (1.0f - std::exp(-seconds / (goal > needle_ ? 0.07f : 0.22f)));
    if (std::abs(needle_ - drawn_) > 0.002f)
    {
        drawn_ = needle_;
        repaint();
    }
}

void NeedleMeter::paint(juce::Graphics& g)
{
    const juce::Rectangle<float> face = getLocalBounds().toFloat().reduced(5.0f);
    const juce::Point<float> pivot(face.getCentreX(), face.getY() + 104.0f);
    const auto angleOf = [](float level) { return (-46.0f + 92.0f * level) * pi / 180.0f; };
    const auto at = [&](juce::Point<float> p, float level, float radius)
    { return p.getPointOnCircumference(radius, angleOf(level)); };
    const juce::Colour print(0xff2a2114);
    face_.draw(
        g, getLocalBounds(), 0,
        [&](juce::Graphics& f)
        {
            f.setColour(light(0.16f));
            f.fillRoundedRectangle(face.expanded(5.0f), 10.0f);
            f.setColour(juce::Colour(0xff121414));
            f.fillRoundedRectangle(face.expanded(4.0f), 9.0f);
            const juce::Path shape = rounded(face, 6.0f);
            f.setGradientFill(radial(
                {face.getCentreX(), face.getBottom() + 9.0f}, face.getWidth() * 0.75f,
                {{0.0, juce::Colour(0xfffff4cf)}, {0.6, juce::Colour(0xfff0dca4)}, {1.0, juce::Colour(0xffcfb673)}}));
            f.fillPath(shape);
            const auto arc = [&](float from, float to, float width, juce::Colour c)
            {
                juce::Path path;
                path.addCentredArc(pivot.x, pivot.y, 74.0f, 74.0f, 0.0f, angleOf(from), angleOf(to), true);
                f.setColour(c);
                f.strokePath(path, juce::PathStrokeType(width));
            };
            arc(0.0f, 0.8f, 2.0f, print);
            arc(0.8f, 1.0f, 6.0f, juce::Colour(0xffc22d14));
            f.setFont(font(Face::condensed, 700, 12));
            for (const auto& [level, mark] :
                 {std::pair{0.0f, "40"}, {0.2f, "30"}, {0.4f, "20"}, {0.6f, "10"}, {0.8f, "3"}, {1.0f, "0"}})
            {
                f.setColour(print);
                f.drawLine({at(pivot, level, 70.0f), at(pivot, level, 80.0f)}, 2.0f);
                f.setColour(level > 0.7f ? juce::Colour(0xffa82410) : print);
                f.drawText(mark, disc(at(pivot, level, 88.0f), 10.0f), juce::Justification::centred, false);
            }
            f.setColour(print);
            f.setFont(font(Face::condensed, 700, 17));
            f.drawText(label_, face.reduced(9.0f, 3.0f), juce::Justification::bottomLeft, false);
        });
    {
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(face.toNearestInt());
        g.setColour(black(0.2f));
        g.drawLine({pivot.translated(3, 0), at(pivot.translated(3, 0), drawn_, 74.0f)}, 2.5f);
        g.setColour(juce::Colour(0xff1a120a));
        g.drawLine({pivot, at(pivot, drawn_, 80.0f)}, 2.0f);
        g.setColour(juce::Colour(0xff1a1613));
        g.fillEllipse(disc(pivot.translated(0, -4.0f), 15.0f));
    }
    glass_.draw(g, getLocalBounds(), 0, [&](juce::Graphics& f) { glass(f, face, 6.0f, 1.0f); });
}

std::unique_ptr<juce::AccessibilityHandler> NeedleMeter::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler>(*this, juce::AccessibilityRole::image);
}

void LadderMeter::show(float level)
{
    const int lit = juce::roundToInt(juce::jlimit(0.0f, 1.0f, std::isfinite(level) ? level : 0.0f) * 17.0f);
    if (lit != lit_)
    {
        lit_ = lit;
        repaint();
    }
}

void LadderMeter::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff1b1e1d));
    for (int i = 0; i < 17; ++i)
    {
        const juce::Colour c(i < 11 ? 0xff4fd07f : i < 14 ? 0xffffd04f : 0xffff4630);
        g.setColour(i < lit_ ? c : c.interpolatedWith(juce::Colour(0xff111413), 0.86f));
        g.fillRect(3, getHeight() - 11 - i * 11, getWidth() - 6, 8);
    }
}
} // namespace rig::ui
