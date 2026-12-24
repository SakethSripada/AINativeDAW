#include "KeyRow.h"
#include "ui/theme/Text.h"

namespace daw::ui
{
int KeyRow::whitesBefore (int key)
{
    static constexpr int before[] { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
    return key / 12 * 7 + before[key % 12];
}

juce::Rectangle<float> KeyRow::areaOf (int key) const
{
    const float width = whiteWidth(), left = area.getX() + (float) (whitesBefore (key) - whitesBefore (first)) * width;
    if (! isBlack (key)) return { left, area.getY(), width, area.getHeight() };
    const float black = width * 0.60f;
    return { left - black * 0.5f, area.getY(), black, area.getHeight() * 0.60f };
}

std::optional<int> KeyRow::keyAt (juce::Point<float> p) const
{
    for (bool black : { true, false })
        for (int key = first; key <= last; ++key)
            if (isBlack (key) == black && areaOf (key).contains (p)) return key;
    return {};
}

void KeyRow::draw (juce::Graphics& g) const
{
    const auto shape = [] (juce::Rectangle<float> r, float radius)
    {
        juce::Path p;
        p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), radius, radius, false, false, true, true);
        return p;
    };

    for (int key = first; key <= last; ++key)
    {
        if (isBlack (key)) continue;
        const auto r = areaOf (key).reduced (0.5f, 0.0f);
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xffb9b4a8), r.getY(), juce::Colour (0xffe9e4d8), r.getY() + r.getHeight() * 0.35f));
        g.fillPath (shape (r, 2.0f));
        g.setColour (juce::Colours::black.withAlpha (0.22f));
        g.fillRect (r.withTop (r.getBottom() - 2.0f).reduced (1.5f, 0.0f));
        g.setColour (juce::Colour (0xff5a5750));
        drawName (g, key);
    }

    for (int key = first; key <= last; ++key)
    {
        if (! isBlack (key)) continue;
        const auto r = areaOf (key);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillPath (shape (r.translated (1.0f, 1.0f), 1.5f));
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff0c0c0d), r.getY(), juce::Colour (0xff2b2c2f), r.getBottom()));
        g.fillPath (shape (r, 1.5f));
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.fillRect (r.reduced (r.getWidth() * 0.22f, 0.0f).withTrimmedBottom (3.0f));
    }
}

void KeyRow::drawPressed (juce::Graphics& g, int key, juce::Colour c) const
{
    const auto r = areaOf (key).reduced (0.5f, 0.0f);
    juce::RectangleList<float> visible (r);
    if (! isBlack (key))
        for (int next : { key - 1, key + 1 })
            if (contains (next) && isBlack (next)) visible.subtract (areaOf (next).expanded (0.5f));
    g.setGradientFill (juce::ColourGradient::vertical (c.withMultipliedAlpha (0.65f), r.getY(), c, r.getBottom()));
    g.fillRectList (visible);
    g.setColour (color::ink);
    drawName (g, key);
}

/** On each C, near its front. */
void KeyRow::drawName (juce::Graphics& g, int key) const
{
    const auto r = areaOf (key).reduced (0.5f, 0.0f);
    if (key % 12 != 0 || r.getWidth() < 11.0f) return;
    drawText (g, "C" + juce::String (key / 12 - 1), TextStyle::tiny, r.toNearestInt().withTop (juce::roundToInt (r.getBottom()) - 13).expanded (2, 0), juce::Justification::centred);
}
}
