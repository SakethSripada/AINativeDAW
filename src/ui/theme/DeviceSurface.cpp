#include "DeviceSurface.h"
#include "ui/theme/Icons.h"

namespace daw::ui
{
namespace
{
constexpr float slats = 7.0f;           // from one slat of a grille to the next

/** Fills all pixels that an area touches, row by row. `toneOf (row, y)` gives the color of a row of the screen, `y` being
    its middle below the top of the area. A surface has only a few tones, and plain rectangles are filled several times
    faster than a gradient or a picture is copied. They end on whole pixels, so nothing shows between them. */
template <class ToneOf>
void fillTones (juce::Graphics& g, const PixelGrid& grid, juce::Rectangle<int> area, ToneOf&& toneOf)
{
    const auto all = grid.enclosing (area.toFloat()), shown = grid.enclosing (g.getClipBounds().toFloat()).getIntersection (all);
    if (shown.isEmpty()) return;
    const auto toneAt = [&] (int row) { return toneOf (row, ((float) row + 0.5f) / grid.scale()); };

    const int first = grid.count (shown.getY() - all.getY()), last = grid.count (shown.getBottom() - all.getY());
    auto next = toneAt (first);
    for (int from = first, to = from; from < last; from = to)
    {
        const auto tone = next;
        while (++to < last && (next = toneAt (to)) == tone) {}
        g.setColour (tone);
        g.fillRect (all.withY (all.getY() + (float) from / grid.scale()).withHeight ((float) (to - from) / grid.scale()));
    }
}

/** Between 0 and 1, wandering from one value to the next as `at` goes up by one. */
float wander (float at, int seed)
{
    const auto valueOf = [&] (int i) { return juce::Random (i * 7919 + seed).nextFloat(); };
    const auto whole = std::floor (at);
    return juce::jmap (at - whole, valueOf ((int) whole), valueOf ((int) whole + 1));
}

/** What the material adds to the color of the plate, in marks that go all across. */
juce::Colour withTexture (juce::Colour plate, Texture texture, int row, float y, const PixelGrid& grid)
{
    if (texture == Texture::brushed)
    {
        juce::Random random (row * 7919);
        return plate.interpolatedWith (random.nextBool() ? juce::Colours::white : juce::Colours::black, 0.016f * random.nextFloat());
    }

    if (texture == Texture::wood)
    {
        const float vein = wander (y / 5.0f, 1) * wander (y / 1.4f, 2);
        return plate.interpolatedWith (juce::Colour (0xff140800), 0.55f * vein * vein);
    }

    if (texture == Texture::grille)
    {
        const int slat = grid.count (std::floor (y / slats) * slats), line = grid.count (grid.line());
        if (row < slat + line)      return plate.interpolatedWith (juce::Colours::black, 0.14f);
        if (row < slat + 2 * line)  return plate.interpolatedWith (juce::Colours::white, 0.025f);
    }

    return plate;
}
}

void drawPlate (juce::Graphics& g, juce::Rectangle<int> whole, const DeviceLook& look)
{
    const PixelGrid grid (g);
    const auto shade = look.plate();
    fillTones (g, grid, whole, [&] (int row, float y) { return withTexture (look.plateAt (shade, y / (float) whole.getHeight()), look.texture, row, y, grid); });
}

void drawGlass (juce::Graphics& g, juce::Rectangle<int> area, const DeviceLook& look, float glow)
{
    const auto shade = look.glass();
    const float height = (float) area.getHeight(), deep = juce::jmin (26.0f, height * 0.16f);
    fillTones (g, PixelGrid (g), area, [&] (int, float y)
    {
        const float down = y / height;
        return shade.top.interpolatedWith (shade.bottom, down).interpolatedWith (look.accent, glow * down * down)
                        .interpolatedWith (juce::Colours::black, 0.34f * juce::jmax (0.0f, 1.0f - y / deep));
    });
}

void finishGlass (juce::Graphics& g, juce::Rectangle<int> area, juce::Colour above, juce::Colour below)
{
    const PixelGrid grid (g);
    const auto a = grid.enclosing (area.toFloat());
    drawCornersOver (g, a, size::radiusSheet, above, topCorners);
    drawCornersOver (g, a, size::radiusSheet, below, bottomCorners);

    const auto line = a.reduced (size::radiusSheet, 0.0f);
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRect (grid.across (line.getX(), line.getY(), line.getWidth()));
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillRect (grid.across (line.getX(), line.getBottom() - grid.line(), line.getWidth()));
}

void drawEmblem (juce::Graphics& g, juce::Rectangle<float> area, const DeviceLook& look, bool isOn)
{
    const auto glyph = (juce::uint64) reinterpret_cast<std::uintptr_t> (look.glyph);
    drawCached (g, PixelGrid (g), ImageCache::Kind::emblem, area, { look.accent.getARGB(), isOn, (juce::uint32) glyph, (juce::uint32) (glyph >> 32) }, [&] (juce::Graphics& to, juce::Rectangle<float> r)
    {
        const float side = r.getWidth();
        const Shade lit { look.accent.interpolatedWith (juce::Colours::white, 0.12f), look.accent.interpolatedWith (juce::Colours::black, 0.12f) };
        drawRaised (to, r, isOn ? lit : Shade (color::control), side * 0.26f);
        to.setColour (isOn ? color::ink : color::text3);
        drawGlyph (to, look.glyph, r.getCentre(), side * 0.66f, 2.3f);
    });
}

juce::Colour colorBehind (const juce::Component& c, int y)
{
    for (auto* parent = c.getParentComponent(); parent != nullptr; parent = parent->getParentComponent())
        if (const auto* ground = dynamic_cast<const Ground*> (parent)) return ground->colorUnder (parent->getLocalPoint (&c, juce::Point<int> (0, y)));
    return color::panel;
}
}
