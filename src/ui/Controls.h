#pragma once

#include "ui/Look.h"

namespace rig::ui
{
/// What the meters, lamps and valves show. 0 to 1. live is false while there is no sound engine.
struct Levels
{
    float in = 0.0f;
    float out = 0.0f;
    bool live = false;
};

/// Where a peak sits on the meters: 40 dB below full scale to full scale, with more room near the top.
[[nodiscard]] float meterLevel(float peak) noexcept;

/// No animation when the desktop asks for less movement.
[[nodiscard]] bool calm();
void setCalm(bool shouldBeCalm);

/// Adds a focus ring that shows for keyboard users and stays away after a mouse click.
template <typename Base> class Focusable : public Base
{
public:
    using Base::Base;
    void focusGained(juce::Component::FocusChangeType cause) override
    {
        ring_ = cause != juce::Component::focusChangedByMouseClick;
        Base::focusGained(cause);
        this->repaint();
    }
    void focusLost(juce::Component::FocusChangeType cause) override
    {
        ring_ = false;
        Base::focusLost(cause);
        this->repaint();
    }
    void paintOverChildren(juce::Graphics& g) override
    {
        if (ring_)
        {
            g.setColour(ringColour);
            g.drawRoundedRectangle(this->getLocalBounds().toFloat().reduced(1.5f), 5.0f, 3.0f);
        }
    }
    [[nodiscard]] bool ringVisible() const noexcept { return ring_; }
    juce::Colour ringColour = colour::onBoard;

private:
    bool ring_ = false;
};

/// Knob, amp dial or fader. One kind of control with three looks.
class Dial final : public Focusable<juce::Slider>
{
public:
    enum class Style : std::uint8_t
    {
        knob,
        amp,
        fader
    };
    struct Paint
    {
        juce::Colour skirtTop{0xff565c5b}, skirtBottom{0xff0c0e0e}, capTop{0xff5b6160}, capBottom{0xff1a1d1d},
            pointer{0xfffbfbf5}, ridge{0xff0a0c0c}, tip{juce::Colours::transparentBlack};
    };

    Dial(const app::ControlSpec& spec, Style style);
    void setPaint(const Paint& paint, juce::Colour ink);
    /// Follows the model. Animated changes turn like motorised knobs.
    void show(float value, bool animate);
    [[nodiscard]] double shownValue() const noexcept { return shown_; }

    std::function<void(float)> onTurn;
    std::function<void()> onGestureEdge;

    void paint(juce::Graphics& g) override;
    juce::String getTextFromValue(double value) override;

private:
    struct Motor final : juce::Timer
    {
        explicit Motor(Dial& d) : dial(d) {}
        void timerCallback() override { dial.turnMotor(); }
        Dial& dial;
        double from = 0.0, start = 0.0;
    };
    void turnMotor();
    void paintRotary(juce::Graphics& g, float proportion);
    void paintFader(juce::Graphics& g, float proportion);
    void paintWords(juce::Graphics& g, juce::Rectangle<float> area, float size);

    const app::ControlSpec& spec_;
    Style style_;
    Paint paint_;
    juce::Colour ink_ = colour::ink;
    double shown_ = 0.0;
    Motor motor_{*this};
    Picture body_, cap_;
    int look_ = 0;
};

/// A round sprung metal button in a hex nut with a lamp. Acts on the way down and springs back.
class Footswitch final : public Focusable<juce::Button>
{
public:
    explicit Footswitch(const juce::String& name);
    void setNumber(int number, juce::Colour ink);
    void setLamp(float brightness); // 0 to 1 while on
    void press();                   // from a number key: down until release()
    void release();
    void paintButton(juce::Graphics& g, bool over, bool down) override;
    [[nodiscard]] juce::Rectangle<int> lampArea() const;
    [[nodiscard]] juce::Rectangle<int> switchArea() const;

private:
    int number_ = 0;
    juce::Colour ink_ = colour::ink;
    float lamp_ = 1.0f;
    Picture nut_, up_, down_;
};

/// Text keys in the styles the app uses.
class Key final : public Focusable<juce::Button>
{
public:
    enum class Style : std::uint8_t
    {
        plain,   // text only, a light key while selected
        raised,  // a physical key
        lamp,    // a small key with a lamp
        heading, // a section name with a lamp
        add,     // a dashed empty slot
        dots,    // options
        handle   // a pedal's name: drag or arrow keys move the pedal
    };
    Key(const juce::String& words, Style style, float size = 16.0f);
    void setInk(juce::Colour ink);
    void paintButton(juce::Graphics& g, bool over, bool down) override;
    [[nodiscard]] int idealWidth() const;
    bool keyPressed(const juce::KeyPress& key) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;

    std::function<void(int)> onNudge;
    std::function<void(const juce::MouseEvent&)> onDrag;
    std::function<void()> onDrop;

private:
    [[nodiscard]] juce::Font words() const;
    Style style_;
    float size_;
    juce::Colour ink_ = colour::onBoard;
};

class DropDown final : public Focusable<juce::ComboBox>
{
public:
    enum class Style : std::uint8_t
    {
        display,
        title
    };
    DropDown(const juce::String& name, Style style, float size);
    ~DropDown() override;
    void setInk(juce::Colour ink);
    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    Style style_;
    float size_;
    juce::Colour ink_ = juce::Colours::white;
};

class NeedleMeter final : public juce::Component
{
public:
    explicit NeedleMeter(const juce::String& label);
    void show(float level, float seconds); // the needle has weight
    [[nodiscard]] float needle() const noexcept { return needle_; }
    void paint(juce::Graphics& g) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    juce::String label_;
    float needle_ = 0.0f, drawn_ = 0.0f;
    Picture face_, glass_;
};

class LadderMeter final : public juce::Component
{
public:
    LadderMeter() { setInterceptsMouseClicks(false, false); }
    void show(float level);
    void paint(juce::Graphics& g) override;

private:
    int lit_ = 0;
};
} // namespace rig::ui
