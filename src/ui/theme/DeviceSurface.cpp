#include "DeviceSurface.h"
#include "ui/theme/Icons.h"

namespace daw::ui
{
namespace
{
/** Rows from light to dark. There are only a few tones, and plain rectangles are quicker to fill than a gradient. */
void fillTones (juce::Graphics& g, juce::Rectangle<int> whole, juce::Rectangle<int> shown, const DeviceLook& look)
{
    const auto toneOf = [&] (int y)
    {
        const int row = y - whole.getY();
        const auto tone = look.plateAt (((float) row + 0.5f) / (float) whole.getHeight());
        if (look.texture != Texture::brushed) return tone;

        // The marks of the brush go all across, so each is a tone of its own.
        juce::Random random (row * 7919);
        return tone.interpolatedWith (random.nextBool() ? juce::Colours::white : juce::Colours::black, 0.016f * random.nextFloat());
    };

    for (int from = shown.getY(), to = from; from < shown.getBottom(); from = to)
    {
        const auto tone = toneOf (from);
        while (to < shown.getBottom() && toneOf (to) == tone) ++to;
        g.setColour (tone);
        g.fillRect (shown.withY (from).withHeight (to - from));
    }
}

/** Wood, light or dots over the whole plate. */
void drawTexture (juce::Graphics& g, juce::Rectangle<float> r, Texture texture)
{
    juce::Random random (8);

    if (texture == Texture::grille)
    {
        g.setColour (juce::Colours::black.withAlpha (0.16f));
        for (int row = 0; (float) row * 7.0f < r.getHeight(); ++row)
            for (float x = row % 2 == 0 ? 0.0f : 3.5f; x < r.getWidth(); x += 7.0f) g.fillEllipse (juce::Rectangle<float> (1.8f, 1.8f).withCentre ({ x, (float) row * 7.0f }));
    }
    else if (texture == Texture::wood)
    {
        for (int i = 0; i < 46; ++i)
        {
            const float y = r.getHeight() * random.nextFloat(), bend = 6.0f * random.nextFloat(), w = r.getWidth();
            juce::Path grain;
            grain.startNewSubPath (0.0f, y);
            grain.cubicTo (w * 0.3f, y + bend, w * 0.6f, y - bend, w, y + bend * 0.5f);
            g.setColour (juce::Colour (0xff140800).withAlpha (0.05f + 0.09f * random.nextFloat()));
            g.strokePath (grain, juce::PathStrokeType (0.8f + 1.8f * random.nextFloat()));
        }
    }
    else if (texture == Texture::dusk)
    {
        juce::ColourGradient light (juce::Colour (0x0db4c4ee), r.getTopLeft(), juce::Colour (0x0dffd9b0), r.getBottomRight(), false);
        light.addColour (0.5, juce::Colour (0x00d9ceca));
        g.setGradientFill (light);
        g.fillRect (r);
    }
}
}

void drawPlate (juce::Graphics& g, juce::Rectangle<int> whole, const DeviceLook& look)
{
    const auto shown = g.getClipBounds().getIntersection (whole);
    if (shown.isEmpty()) return;
    if (look.texture == Texture::plain || look.texture == Texture::weight || look.texture == Texture::brushed) return fillTones (g, whole, shown, look);

    drawCached (g, PixelGrid (g), ImageCache::Kind::plate, whole.toFloat(), { look.accent.getARGB(), (juce::uint32) look.texture, (juce::uint32) juce::roundToInt (look.tint * 1000.0f) }, [&] (juce::Graphics& to, juce::Rectangle<float> r)
    {
        const auto all = whole.withZeroOrigin();
        fillTones (to, all, all, look);
        drawTexture (to, r, look.texture);
    }, true);
}

void drawGlass (juce::Graphics& g, juce::Rectangle<int> area, const DeviceLook& look, float glow)
{
    // The wide round light is what costs, so there is a picture of it for each size.
    drawCached (g, PixelGrid (g), ImageCache::Kind::glass, area.toFloat(), { look.accent.getARGB(), (juce::uint32) juce::roundToInt (glow * 1000.0f) }, [&] (juce::Graphics& to, juce::Rectangle<float> r)
    {
        const auto shade = look.glass();
        to.setGradientFill (juce::ColourGradient::vertical (shade.top, r.getY(), shade.bottom, r.getBottom()));
        to.fillRect (r);

        const juce::Point<float> light { r.getCentreX(), r.getHeight() * 1.05f };
        to.setGradientFill ({ look.accent.withAlpha (glow), light, look.accent.withAlpha (0.0f), light.translated (r.getWidth() * 0.62f, 0.0f), true });
        to.fillRect (r);

        const float deep = juce::jmin (26.0f, r.getHeight() * 0.16f);
        to.setGradientFill (juce::ColourGradient::vertical (juce::Colours::black.withAlpha (0.34f), 0.0f, juce::Colours::transparentBlack, deep));
        to.fillRect (r.withHeight (deep));

        to.setGradientFill (juce::ColourGradient::vertical (juce::Colours::black.withAlpha (0.55f), r.getY(), juce::Colours::white.withAlpha (0.10f), r.getBottom()));
        to.drawRoundedRectangle (r.reduced (0.5f), size::radiusSheet - 0.5f, 1.0f);
    }, true);
}

void finishGlass (juce::Graphics& g, juce::Rectangle<int> area, juce::Colour above, juce::Colour below)
{
    const auto a = area.toFloat();
    drawCornersOver (g, a, size::radiusSheet, above, topCorners);
    drawCornersOver (g, a, size::radiusSheet, below, bottomCorners);

    const auto line = a.reduced (size::radiusSheet, 0.0f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRect (line.withHeight (1.0f));
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillRect (line.withTop (line.getBottom() - 1.0f));
}

void drawEmblem (juce::Graphics& g, juce::Rectangle<float> area, const DeviceLook& look, bool isOn)
{
    const float side = area.getWidth();
    const Shade lit { look.accent.interpolatedWith (juce::Colours::white, 0.12f), look.accent.interpolatedWith (juce::Colours::black, 0.12f) };
    drawRaised (g, area, isOn ? lit : Shade (color::control), side * 0.26f);
    g.setColour (isOn ? color::ink : color::text3);
    drawGlyph (g, look.glyph, area.getCentre(), side * 0.66f, 2.3f);
}

juce::Colour colorBehind (const juce::Component& c, int y)
{
    for (auto* parent = c.getParentComponent(); parent != nullptr; parent = parent->getParentComponent())
        if (const auto* ground = dynamic_cast<const Ground*> (parent)) return ground->colorUnder (parent->getLocalPoint (&c, juce::Point<int> (0, y)));
    return color::panel;
}
}
