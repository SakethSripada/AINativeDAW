#include "ReductionDial.h"

namespace daw::ui
{
namespace
{
constexpr float most = 20.0f;
}

/** Nothing is at the right end and 20 dB at the left. */
float ReductionDial::angleOf (float db) const
{
    constexpr float reach = juce::MathConstants<float>::halfPi - 0.18f;
    return reach * (1.0f - 2.0f * std::pow (juce::jlimit (0.0f, 1.0f, db / most), 0.62f));
}

void ReductionDial::setScale (juce::Point<int> p, int r, bool large)
{
    if (pivot == p && radius == r && isLarge == large) return;
    pivot = p;
    radius = r;
    isLarge = large;
    resized();
    repaint();
}

void ReductionDial::refresh()
{
    DeviceDisplay::refresh();

    // It rises at once and falls so slowly that the number can be read.
    const float now = device.workspace.transport.isPlaying() ? device.meter (meter) : 0.0f;
    const float next = juce::jmax (now, shownReduction - juce::jmax (0.02f, shownReduction * 0.06f), 0.0f);
    if (std::exchange (shownReduction, next) != next) repaint();
}

void ReductionDial::drawGround (juce::Graphics& g)
{
    const auto center = pivot.toFloat();
    const float r = (float) radius;
    juce::Path arc;
    arc.addCentredArc (center.x, center.y, r, r, 0.0f, angleOf (most), angleOf (0.0f), true);
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.strokePath (arc, juce::PathStrokeType (r * 0.15f));

    for (int db : { 0, 1, 2, 3, 5, 7, 10, 15, 20 })
    {
        const float angle = angleOf ((float) db);
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.drawLine ({ center.getPointOnCircumference (r * 1.13f, angle), center.getPointOnCircumference (r * 1.20f, angle) }, 1.0f);
        if (db != 0 && db != 3 && db != 7 && db != 20 && ! (isLarge && db == 10)) continue;
        g.setColour (color::text2);
        const auto place = juce::Rectangle<int> (14, 13).withCentre (center.getPointOnCircumference (r * 1.2f + 9.0f, angle).roundToInt());
        drawText (g, juce::String (db), TextStyle::small, place.constrainedWithin (getLocalBounds().reduced (3)), juce::Justification::centred);
    }

    if (! isLarge) return;
    g.setColour (color::text2);
    drawText (g, "dB turned down now", TextStyle::small, { 0, pivot.y + 49, getWidth(), 14 }, juce::Justification::centred);
}

void ReductionDial::draw (juce::Graphics& g)
{
    const auto center = pivot.toFloat();
    const float r = (float) radius, angle = angleOf (shownReduction);

    if (shownReduction > 0.02f)
    {
        juce::ColourGradient heat (juce::Colour (0xffff7a45), center.x - r, 0.0f, device.color(), center.x + r, 0.0f, false);
        heat.addColour (0.45, color::reduction);
        juce::Path arc;
        arc.addCentredArc (center.x, center.y, r, r, 0.0f, angle, angleOf (0.0f), true);
        g.setGradientFill (heat);
        g.strokePath (arc, juce::PathStrokeType (r * 0.15f));
    }

    juce::Path needle;
    needle.addTriangle (center.getPointOnCircumference (3.0f, angle - juce::MathConstants<float>::halfPi), center.getPointOnCircumference (r * 1.05f, angle), center.getPointOnCircumference (3.0f, angle + juce::MathConstants<float>::halfPi));
    g.setColour (color::select);
    g.fillPath (needle);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff6a7076), center.y - 6.0f, juce::Colour (0xff2b2e31), center.y + 6.0f));
    g.fillEllipse (juce::Rectangle<float> (13.0f, 13.0f).withCentre (center));

    g.setColour (color::text);
    const auto number = shownReduction < 0.05f ? juce::String ("0.0") : decibelText (-shownReduction);
    if (isLarge) drawText (g, number, TextStyle::readout, { 0, pivot.y + 23, getWidth(), 26 }, juce::Justification::centred);
    else         drawText (g, number + " dB", TextStyle::display, { 0, pivot.y + 14, getWidth(), 20 }, juce::Justification::centred);
}
}
