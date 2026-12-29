#pragma once

#include "app/Catalogue.h"

#include <functional>
#include <initializer_list>
#include <juce_gui_basics/juce_gui_basics.h>
#include <utility>

/// Colours, lettering, textures and light. The rules are in docs/design/DESIGN.md.
namespace rig::ui
{
namespace colour
{
inline const juce::Colour ink{0xff17191a};
inline const juce::Colour white{0xfff4f5f1};
inline const juce::Colour onBoard{0xffeceee8};
inline const juce::Colour lamp{0xffff4630};
inline const juce::Colour live{0xff1f6a48};
inline const juce::Colour dirt{0xffbf411d};
inline const juce::Colour movement{0xffe3b23c};
inline const juce::Colour space{0xff235d71};
inline const juce::Colour utility{0xffdcded8};
} // namespace colour

[[nodiscard]] juce::Colour paintOf(app::Family family);
[[nodiscard]] juce::Colour inkOn(app::Family family);
[[nodiscard]] juce::String text(std::string_view utf8);

enum class Face : std::uint8_t
{
    normal,
    condensed,
    extraCondensed
};
[[nodiscard]] juce::Font font(Face face, float weight, float pixels);
/// The largest font up to `pixels` at which the text fits the width.
[[nodiscard]] juce::Font fittingFont(Face face, float weight, float pixels, const juce::String& words, float width);

using Stops = std::initializer_list<std::pair<double, juce::Colour>>;
[[nodiscard]] juce::ColourGradient vertical(juce::Rectangle<float> area, Stops stops);
[[nodiscard]] juce::ColourGradient radial(juce::Point<float> centre, float radius, Stops stops);
[[nodiscard]] juce::Colour black(float alpha);
[[nodiscard]] juce::Colour light(float alpha);

enum class Texture : std::uint8_t
{
    grain,
    brushed,
    vinyl
};
void fillTexture(juce::Graphics& g, const juce::Path& shape, Texture texture, float strength);
[[nodiscard]] juce::Path rounded(juce::Rectangle<float> area, float radius);
void shadow(juce::Graphics& g, const juce::Path& shape, float alpha, int blur, int drop);
/// Light on the top edge, shade on the bottom edge.
void bevel(juce::Graphics& g, juce::Rectangle<float> area, float radius, float topLight, float bottomShade);
/// A diagonal window reflection.
void glass(juce::Graphics& g, juce::Rectangle<float> area, float radius, float strength);
/// A jewel lamp. brightness 0 is off.
void lamp(juce::Graphics& g, juce::Point<float> centre, float radius, float brightness, bool spill);
void brushedPanel(juce::Graphics& g, juce::Rectangle<float> area);
void raisedKey(juce::Graphics& g, juce::Rectangle<float> area, bool down, juce::Colour top, juce::Colour bottom);

/// Draws once, then reuses the picture until the size, screen scale or key changes.
class Picture
{
public:
    void draw(juce::Graphics& g, juce::Rectangle<int> area, int key, const std::function<void(juce::Graphics&)>& paint,
              float opacity = 1.0f);

private:
    juce::Image image_;
    juce::Rectangle<int> size_;
    float scale_ = 0.0f;
    int key_ = -1;
};

/// Menus and drop-down lists.
class Look final : public juce::LookAndFeel_V4
{
public:
    Look();
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackgroundWithOptions(juce::Graphics& g, int width, int height,
                                            const juce::PopupMenu::Options& options) override;
    int getPopupMenuBorderSizeWithOptions(const juce::PopupMenu::Options& options) override;
};
} // namespace rig::ui
