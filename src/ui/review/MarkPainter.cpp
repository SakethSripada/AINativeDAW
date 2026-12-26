#include "MarkPainter.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void drawMarkOutline (juce::Graphics& g, juce::Rectangle<float> area, Marks::Type type, bool isChosen, float radius)
{
    constexpr float thickness = 1.75f;
    const bool isRemoved = type == Marks::Type::removed;
    juce::Path outline;
    outline.addRoundedRectangle (area.reduced (thickness / 2.0f), innerRadius (radius, thickness / 2.0f));
    g.setColour ((isRemoved ? color::text2 : color::proposal).withMultipliedAlpha (isChosen ? 1.0f : 0.4f));
    g.strokePath (outline, juce::PathStrokeType (thickness));
}

void drawHatching (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour lines)
{
    const auto visible = area.getIntersection (g.getClipBounds().toFloat());
    if (visible.isEmpty()) return;
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (visible.getSmallestIntegerContainer());
    g.setColour (lines);

    // In step with the page rather than the area, so that scrolling doesn't make them crawl.
    constexpr float spacing = 6.0f;
    const float height = visible.getHeight();
    for (float x = std::floor ((visible.getX() - height) / spacing) * spacing; x < visible.getRight(); x += spacing)
        g.drawLine (x, visible.getBottom(), x + height, visible.getY(), 1.0f);
}

void drawMarkTab (juce::Graphics& g, juce::Rectangle<float> area, Marks::Type type)
{
    const auto tab = area.withSize (markTabSize, juce::jmin (markTabSize, area.getHeight()));
    fillRounded (g, tab, type == Marks::Type::removed ? color::text2 : color::proposal, size::radiusItem, Corners (topLeft | bottomRight));
    g.setColour (color::ink);
    const auto sign = tab.withSizeKeepingCentre (6.0f, 6.0f);

    if (type == Marks::Type::changed)
    {
        juce::Path triangle;
        triangle.addTriangle (sign.getCentreX(), sign.getY(), sign.getRight(), sign.getBottom(), sign.getX(), sign.getBottom());
        return g.strokePath (triangle, juce::PathStrokeType (1.2f));
    }

    g.fillRect (sign.withSizeKeepingCentre (sign.getWidth(), 1.4f));
    if (type == Marks::Type::added) g.fillRect (sign.withSizeKeepingCentre (1.4f, sign.getHeight()));
}
}
