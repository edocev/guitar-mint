#include "ui/Look.h"

#include "RigFonts.h"

#include <array>
#include <cmath>
#include <map>
#include <vector>

namespace rig::ui
{
juce::Colour paintOf(app::Family family)
{
    switch (family)
    {
    case app::Family::dirt:
        return colour::dirt;
    case app::Family::movement:
        return colour::movement;
    case app::Family::space:
        return colour::space;
    case app::Family::utility:
        break;
    }
    return colour::utility;
}

juce::Colour inkOn(app::Family family)
{
    return family == app::Family::dirt || family == app::Family::space ? juce::Colours::white : colour::ink;
}

juce::String text(std::string_view utf8)
{
    return juce::String::fromUTF8(utf8.data(), static_cast<int>(utf8.size()));
}

juce::Font font(Face face, float weight, float pixels)
{
    static const std::array faces{
        juce::Typeface::createSystemTypefaceFor(fonts::SofiaSans_ttf, fonts::SofiaSans_ttfSize),
        juce::Typeface::createSystemTypefaceFor(fonts::SofiaSansCondensed_ttf, fonts::SofiaSansCondensed_ttfSize),
        juce::Typeface::createSystemTypefaceFor(fonts::SofiaSansExtraCondensed_ttf,
                                                fonts::SofiaSansExtraCondensed_ttfSize)};
    static std::map<std::pair<Face, int>, juce::Typeface::Ptr> weights; // message thread only
    juce::Typeface::Ptr& typeface = weights[{face, juce::roundToInt(weight)}];
    if (typeface == nullptr)
    {
        const std::array settings{juce::FontVariableSetting{"wght", weight}};
        typeface = faces[static_cast<std::size_t>(face)]->cloneWithVariableSettings(settings);
    }
    return juce::Font(juce::FontOptions(typeface).withPointHeight(pixels));
}

juce::Font fittingFont(Face face, float weight, float pixels, const juce::String& words, float width)
{
    const float needed = juce::GlyphArrangement::getStringWidth(font(face, weight, pixels), words);
    return font(face, weight, needed > width ? std::floor(pixels * width / needed * 2.0f) / 2.0f : pixels);
}

juce::ColourGradient vertical(juce::Rectangle<float> area, Stops stops)
{
    juce::ColourGradient gradient;
    gradient.point1 = area.getTopLeft();
    gradient.point2 = area.getBottomLeft();
    for (const auto& [at, c] : stops)
    {
        gradient.addColour(at, c);
    }
    return gradient;
}

juce::ColourGradient radial(juce::Point<float> centre, float radius, Stops stops)
{
    juce::ColourGradient gradient;
    gradient.isRadial = true;
    gradient.point1 = centre;
    gradient.point2 = centre.translated(radius, 0.0f);
    for (const auto& [at, c] : stops)
    {
        gradient.addColour(at, c);
    }
    return gradient;
}

juce::Colour black(float alpha)
{
    return juce::Colours::black.withAlpha(alpha);
}
juce::Colour light(float alpha)
{
    return juce::Colours::white.withAlpha(alpha);
}

namespace
{
constexpr int tile = 256;
constexpr std::size_t tilePixels = std::size_t{tile} * tile;

constexpr std::size_t cell(int x, int y, int width) noexcept
{
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x);
}

/// Smooth noise that repeats every `tile` pixels. cellX and cellY must divide `tile`.
std::vector<float> noise(int cellX, int cellY, juce::int64 seed)
{
    const int columns = tile / cellX;
    const int rows = tile / cellY;
    juce::Random random(seed);
    std::vector<float> grid(static_cast<std::size_t>(columns) * static_cast<std::size_t>(rows));
    for (float& value : grid)
    {
        value = random.nextFloat();
    }
    const auto at = [&](int x, int y) { return grid[cell(x % columns, y % rows, columns)]; };
    const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
    std::vector<float> out(tilePixels);
    for (int y = 0; y < tile; ++y)
    {
        for (int x = 0; x < tile; ++x)
        {
            const float tx = ease(static_cast<float>(x % cellX) / static_cast<float>(cellX));
            const float ty = ease(static_cast<float>(y % cellY) / static_cast<float>(cellY));
            const int gx = x / cellX;
            const int gy = y / cellY;
            const float top = juce::jmap(tx, at(gx, gy), at(gx + 1, gy));
            const float bottom = juce::jmap(tx, at(gx, gy + 1), at(gx + 1, gy + 1));
            out[cell(x, y, tile)] = juce::jmap(ty, top, bottom);
        }
    }
    return out;
}

/// Turns shade (-1 dark to 1 light) into a black or white see-through overlay.
juce::Image overlay(const std::vector<float>& shade)
{
    juce::Image image(juce::Image::ARGB, tile, tile, true, juce::SoftwareImageType());
    for (int y = 0; y < tile; ++y)
    {
        for (int x = 0; x < tile; ++x)
        {
            const float s = juce::jlimit(-1.0f, 1.0f, shade[cell(x, y, tile)]);
            image.setPixelAt(x, y, s < 0.0f ? black(-s) : light(s));
        }
    }
    return image;
}

juce::Image makeTexture(Texture texture)
{
    std::vector<float> shade;
    if (texture == Texture::grain)
    {
        shade = noise(1, 1, 4);
        for (float& s : shade)
        {
            s = s - 0.5f;
        }
    }
    else if (texture == Texture::brushed)
    {
        shade = noise(128, 1, 9);
        const std::vector<float> fine = noise(32, 2, 10);
        for (std::size_t i = 0; i < shade.size(); ++i)
        {
            shade[i] = (shade[i] - 0.5f) + 0.5f * (fine[i] - 0.5f);
        }
    }
    else
    {
        // A pebbled surface lit from above: the slope from one row to the next is the shade.
        const std::vector<float> wide = noise(4, 4, 6);
        const std::vector<float> fine = noise(2, 2, 7);
        const auto height = [&](int x, int y)
        {
            const auto i = cell(x, (y + tile) % tile, tile);
            return wide[i] + 0.4f * fine[i];
        };
        shade.resize(wide.size());
        for (int y = 0; y < tile; ++y)
        {
            for (int x = 0; x < tile; ++x)
            {
                shade[cell(x, y, tile)] = height(x, y + 1) - height(x, y - 1);
            }
        }
    }
    return overlay(shade);
}
} // namespace

void fillTexture(juce::Graphics& g, const juce::Path& shape, Texture texture, float strength)
{
    static const std::array textures{makeTexture(Texture::grain), makeTexture(Texture::brushed),
                                     makeTexture(Texture::vinyl)};
    g.setTiledImageFill(textures[static_cast<std::size_t>(texture)], 0, 0, strength);
    g.fillPath(shape);
}

juce::Path rounded(juce::Rectangle<float> area, float radius)
{
    juce::Path path;
    path.addRoundedRectangle(area, radius);
    return path;
}

void shadow(juce::Graphics& g, const juce::Path& shape, float alpha, int blur, int drop)
{
    juce::DropShadow(black(alpha), blur, {0, drop}).drawForPath(g, shape);
}

void bevel(juce::Graphics& g, juce::Rectangle<float> area, float radius, float topLight, float bottomShade)
{
    const juce::Path shape = rounded(area, radius);
    const auto edge = [&](float move, juce::Colour c)
    {
        juce::Path rim = shape;
        rim.addRoundedRectangle(area.translated(0.0f, move), radius);
        rim.setUsingNonZeroWinding(false);
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(shape);
        g.setColour(c);
        g.fillPath(rim);
    };
    edge(1.5f, light(topLight));
    if (bottomShade > 0.0f)
    {
        edge(-3.5f, black(bottomShade));
    }
}

void glass(juce::Graphics& g, juce::Rectangle<float> area, float radius, float strength)
{
    const juce::Graphics::ScopedSaveState saved(g);
    g.reduceClipRegion(rounded(area, radius));
    const float lean = area.getHeight() * 0.4f;
    const auto band = [&](float from, float to, float alpha)
    {
        const float x0 = area.getX() + area.getWidth() * from;
        const float x1 = area.getX() + area.getWidth() * to;
        juce::Path path;
        path.addQuadrilateral(x0 + lean, area.getY(), x1 + lean, area.getY(), x1, area.getBottom(), x0,
                              area.getBottom());
        g.setGradientFill(juce::ColourGradient(light(alpha * 1.6f), area.getTopLeft(), light(alpha * 0.6f),
                                               area.getBottomLeft(), false));
        g.fillPath(path);
    };
    band(-0.5f, 0.3f, 0.12f * strength);
    band(0.37f, 0.44f, 0.08f * strength);
    g.setGradientFill(
        vertical(area.withHeight(area.getHeight() * 0.28f), {{0.0, light(0.2f * strength)}, {1.0, light(0.0f)}}));
    g.fillRect(area.withHeight(area.getHeight() * 0.28f));
    g.setColour(light(0.5f * strength));
    g.drawRoundedRectangle(area.reduced(0.5f), radius, 0.8f);
}

void lamp(juce::Graphics& g, juce::Point<float> centre, float radius, float brightness, bool spill)
{
    const auto disc = [&](float r) { return juce::Rectangle<float>(2 * r, 2 * r).withCentre(centre); };
    const bool on = brightness > 0.0f;
    if (on && spill)
    {
        const float reach = radius * 3.1f;
        const juce::Colour glow = colour::lamp.withAlpha(0.75f * juce::jmin(1.0f, brightness));
        g.setGradientFill(
            radial(centre, reach, {{0.0, glow}, {0.7, glow.withAlpha(0.0f)}, {1.0, glow.withAlpha(0.0f)}}));
        g.fillEllipse(disc(reach));
    }
    g.setColour(black(0.5f));
    g.fillEllipse(disc(radius + 3.0f).translated(0.0f, 1.0f));
    g.setGradientFill(
        vertical(disc(radius + 2.4f), {{0.0, juce::Colour(0xffe4e7e3)}, {1.0, juce::Colour(0xff747a76)}}));
    g.fillEllipse(disc(radius + 2.4f));
    if (on)
    {
        const float dim = juce::jlimit(0.0f, 1.0f, 0.42f + 0.58f * brightness);
        const auto shade = [dim](juce::uint32 c)
        { return juce::Colour(0xff2a0d0a).interpolatedWith(juce::Colour(c), dim); };
        g.setGradientFill(
            radial(centre, radius, {{0.0, shade(0xffffc0a8)}, {0.48, shade(0xffff4630)}, {1.0, shade(0xffb51f0e)}}));
    }
    else
    {
        g.setGradientFill(radial(centre, radius, {{0.0, juce::Colour(0xff5a1b14)}, {1.0, juce::Colour(0xff2a0d0a)}}));
    }
    g.fillEllipse(disc(radius));
    const juce::Point<float> shine = centre.translated(-radius * 0.32f, -radius * 0.42f);
    g.setGradientFill(radial(shine, radius * 0.5f, {{0.0, light(on ? 0.95f : 0.65f)}, {1.0, light(0.0f)}}));
    g.fillEllipse(juce::Rectangle<float>(radius, radius).withCentre(shine));
}

void brushedPanel(juce::Graphics& g, juce::Rectangle<float> area)
{
    const juce::Path shape = rounded(area, 9.0f);
    shadow(g, shape, 0.45f, 22, 14);
    shadow(g, shape, 0.35f, 4, 3);
    g.setGradientFill(vertical(
        area, {{0.0, juce::Colour(0xffe4e5e0)}, {0.55, juce::Colour(0xffb9bcb6)}, {1.0, juce::Colour(0xffa3a7a1)}}));
    g.fillPath(shape);
    fillTexture(g, shape, Texture::brushed, 0.13f);
    bevel(g, area, 9.0f, 0.95f, 0.25f);
}

void raisedKey(juce::Graphics& g, juce::Rectangle<float> area, bool down, juce::Colour top, juce::Colour bottom)
{
    const float drop = down ? 1.0f : 4.0f;
    const juce::Rectangle<float> face = area.withTrimmedBottom(4.0f).translated(0.0f, down ? 3.0f : 0.0f);
    shadow(g, rounded(face, 6.0f), 0.4f, 7, 6);
    g.setColour(bottom.darker(0.75f));
    g.fillPath(rounded(face.translated(0.0f, drop), 6.0f));
    g.setGradientFill(vertical(face, {{0.0, top}, {1.0, bottom}}));
    g.fillPath(rounded(face, 6.0f));
    bevel(g, face, 6.0f, 0.8f, 0.0f);
}

void Picture::draw(juce::Graphics& g, juce::Rectangle<int> area, int key,
                   const std::function<void(juce::Graphics&)>& paint, float opacity)
{
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (image_.isNull() || !juce::exactlyEqual(scale, scale_) || key != key_ || area.withZeroOrigin() != size_)
    {
        scale_ = scale;
        key_ = key;
        size_ = area.withZeroOrigin();
        image_ = juce::Image(
            juce::Image::ARGB, juce::roundToInt(std::ceil(static_cast<float>(area.getWidth()) * scale)),
            juce::roundToInt(std::ceil(static_cast<float>(area.getHeight()) * scale)), true, juce::SoftwareImageType());
        juce::Graphics inner(image_);
        inner.addTransform(juce::AffineTransform::scale(scale));
        paint(inner);
    }
    g.setOpacity(opacity);
    g.drawImageTransformed(image_, juce::AffineTransform::scale(1.0f / scale).translated(area.toFloat().getTopLeft()));
    g.setOpacity(1.0f);
}

Look::Look()
{
    setDefaultSansSerifTypeface(font(Face::normal, 500, 16).getTypefacePtr());
    setColour(juce::PopupMenu::textColourId, juce::Colours::white);
    setColour(juce::PopupMenu::highlightedBackgroundColourId, juce::Colour(0xff535a57));
    setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour(juce::PopupMenu::backgroundColourId, juce::Colour(0xff262b29));
}

juce::Font Look::getPopupMenuFont()
{
    return font(Face::normal, 600, 16);
}

int Look::getPopupMenuBorderSizeWithOptions(const juce::PopupMenu::Options&)
{
    return 6;
}

void Look::drawPopupMenuBackgroundWithOptions(juce::Graphics& g, int width, int height, const juce::PopupMenu::Options&)
{
    const juce::Rectangle<float> area(static_cast<float>(width), static_cast<float>(height));
    g.setGradientFill(vertical(
        area, {{0.0, juce::Colour(0xff434a47)}, {0.4, juce::Colour(0xff272c2a)}, {1.0, juce::Colour(0xff1f2422)}}));
    g.fillRect(area);
    g.setColour(light(0.34f));
    g.drawRect(area, 1.0f);
}
} // namespace rig::ui
