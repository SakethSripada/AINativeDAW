#include "DrawbarDisplay.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
namespace
{
/** What one hears of each, beside the note that is played. */
constexpr std::array<const char*, 9> heard { "Octave below", "Fifth", "Note", "Octave", "+ Fifth", "2 octaves", "+ Third", "+ Fifth", "3 octaves" };
constexpr std::array<const char*, 9> heardShort { "Sub", "5th", "Note", "8ve", "+5th", "2 oct", "+3rd", "+5th", "3 oct" };

/** As on the instrument: brown for what is below the note, white for its octaves, black for what lies between. */
constexpr std::array<int, 9> family { 0, 0, 1, 1, 2, 1, 2, 2, 1 };
const std::array<juce::Colour, 3> tints { juce::Colour (0xff8a5236), juce::Colour (0xffe6dfcf), juce::Colour (0xff3a3d42) };
}

DrawbarDisplay::DrawbarDisplay (ShownDevice& d) : DeviceDisplay (d)     { keepLayers (0.12f); }

juce::Rectangle<float> DrawbarDisplay::gripOf (int bar) const
{
    const float width = juce::jmin (42.0f, cellWidth() - 6.0f), x = 8.0f + cellWidth() * ((float) bar + 0.5f);
    return { x - width * 0.5f, slotTop + value (idOf (bar)) / 8.0f * travel(), width, gripHeight() };
}

std::vector<DeviceDisplay::Handle> DrawbarDisplay::handles() const
{
    std::vector<Handle> result;
    for (int i = 0; i < numBars; ++i)
    {
        Handle h { "Drawbar " + toJuce (device.info (device.indexOf (idOf (i))).name), gripOf (i).getCentre(), {},
                   { idOf (i), [from = slotTop + gripHeight() * 0.5f, height = travel()] (float y) { return juce::jlimit (0.0, 8.0, (double) ((y - from) / height * 8.0f)); } } };
        h.reach = gripOf (i).getWidth() * 0.5f + 3.0f;
        h.isDrawn = false;
        result.push_back (std::move (h));
    }
    return result;
}

void DrawbarDisplay::drawGround (juce::Graphics& g)
{
    // The rail that the bars come out of.
    const juce::Rectangle<float> rail (6.0f, 22.0f, (float) getWidth() - 12.0f, slotTop - 20.0f);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff6e7277), rail.getY(), juce::Colour (0xff2e3134), rail.getBottom()));
    g.fillRoundedRectangle (rail, 3.0f);

    const PixelGrid grid (g);
    for (int step = 1; step <= 8; ++step)
    {
        g.setColour (juce::Colours::white.withAlpha (step % 4 == 0 ? 0.08f : 0.035f));
        g.fillRect (grid.across (8.0f, slotTop + gripHeight() + (float) step / 8.0f * travel(), (float) getWidth() - 16.0f));
    }

    for (int i = 0; i < numBars; ++i)
    {
        const auto cell = juce::Rectangle<float> (8.0f + cellWidth() * (float) i, 0.0f, cellWidth(), 20.0f).toNearestInt();
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (juce::Rectangle<float> (gripOf (i).getWidth() * 0.66f, travel() + gripHeight() + 2.0f).withPosition (gripOf (i).getCentreX() - gripOf (i).getWidth() * 0.33f, slotTop), 3.0f);
        g.setColour (color::text);
        drawText (g, toJuce (device.info (device.indexOf (idOf (i))).name), TextStyle::smallStrong, cell.withTrimmedTop (4), juce::Justification::centred);
        g.setColour (color::text2);
        drawText (g, cellWidth() > 50.0f ? heard[(std::size_t) i] : heardShort[(std::size_t) i], TextStyle::tiny, cell.withY (getHeight() - (int) wordsHeight).withHeight (14), juce::Justification::centred);
    }
}

void DrawbarDisplay::drawShape (juce::Graphics& g)
{
    for (int i = 0; i < numBars; ++i)
    {
        const auto grip = gripOf (i);
        const auto bar = grip.withTop (slotTop - 4.0f).withBottom (grip.getY() + 3.0f).reduced (grip.getWidth() * 0.20f, 0.0f);

        // The part that is pulled out carries its numbers, and the last one that shows is how loud it is.
        g.setGradientFill ({ device.color().interpolatedWith (juce::Colours::white, 0.35f), bar.getX(), 0.0f, device.color().darker (0.25f), bar.getRight(), 0.0f, false });
        g.fillRect (bar);
        g.setColour (color::ink);
        for (int step = 1; step <= 8; ++step)
            if (const float y = slotTop + ((float) step - 0.5f) / 8.0f * travel(); y + 5.0f < grip.getY())
                drawText (g, juce::String (step), TextStyle::tiny, juce::Rectangle<int> (juce::roundToInt (bar.getWidth()), 11).withCentre (juce::Point<float> (bar.getCentreX(), y).roundToInt()), juce::Justification::centred);

        const auto tint = tints[(std::size_t) family[(std::size_t) i]];
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillRoundedRectangle (grip.translated (0.0f, 3.0f).expanded (1.0f, 0.0f), 5.0f);
        juce::ColourGradient round (tint.interpolatedWith (juce::Colours::white, 0.22f), 0.0f, grip.getY(), tint.darker (0.55f), 0.0f, grip.getBottom(), false);
        round.addColour (0.45, tint);
        g.setGradientFill (round);
        g.fillRoundedRectangle (grip, 5.0f);
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.fillRect (grip.reduced (5.0f, 0.0f).withHeight (1.0f));

        // Where the finger goes.
        g.setColour (juce::Colours::black.withAlpha (0.28f));
        g.fillRoundedRectangle (juce::Rectangle<float> (grip.getWidth() * 0.55f, 3.0f).withCentre (grip.getCentre()), 1.5f);
    }
}

void DrawbarDisplay::draw (juce::Graphics& g)
{
    const auto current = currentHandle();
    if (current.isEmpty()) return;
    for (auto& h : handles())
        if (h.name == current) drawSolidRing (g, juce::Rectangle<float> (gripOf (0).getWidth(), gripHeight()).withCentre (h.at).expanded (2.0f), 7.0f);
}
}
