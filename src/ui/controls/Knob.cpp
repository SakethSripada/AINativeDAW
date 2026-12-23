#include "Knob.h"

namespace daw::ui
{
namespace
{
constexpr float sweep = juce::MathConstants<float>::pi * 0.75f;     // to either side of twelve o'clock
}

void drawKnob (juce::Graphics& g, juce::Rectangle<float> area, double fraction, double arcFrom, juce::Colour arc, bool isHovered, bool isEnabled)
{
    const auto diameter = area.getWidth();
    const bool isSmall = diameter < 26.0f;
    const auto stroke = isSmall ? 2.0f : 2.5f;
    const auto radius = diameter / 2.0f - stroke / 2.0f - 0.25f;
    const auto face = radius - stroke / 2.0f - (isSmall ? 1.6f : 2.0f);
    const auto centre = area.getCentre();
    const auto angleOf = [] (double f) { return sweep * (float) (2.0 * f - 1.0); };

    // One path is reused, because knobs are redrawn on every step of a drag.
    static thread_local juce::Path path;

    const auto drawArc = [&] (float from, float to, juce::Colour c)
    {
        path.clear();
        path.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, from, to, true);
        g.setColour (c);
        g.strokePath (path, juce::PathStrokeType (stroke));
    };

    drawArc (-sweep, sweep, colour::trough);
    if (std::abs (fraction - arcFrom) > 0.001)
        drawArc (juce::jmin (angleOf (arcFrom), angleOf (fraction)), juce::jmax (angleOf (arcFrom), angleOf (fraction)), isEnabled ? arc : colour::textOff);

    g.setColour (isHovered ? colour::controlHover.brighter (0.12f) : isEnabled ? colour::controlHover : colour::control);
    g.fillEllipse (juce::Rectangle<float> (face * 2.0f, face * 2.0f).withCentre (centre));

    path.clear();
    path.addCentredArc (centre.x, centre.y, face - 0.5f, face - 0.5f, 0.0f, -1.2f, 1.2f, true);
    g.setColour (juce::Colours::white.withAlpha (0.13f));
    g.strokePath (path, juce::PathStrokeType (1.0f));

    const auto angle = angleOf (fraction);
    g.setColour (isEnabled ? colour::on : colour::textOff);
    g.drawLine ({ centre.getPointOnCircumference (face * 0.35f, angle), centre.getPointOnCircumference (face - 0.4f, angle) }, isSmall ? 1.6f : 2.0f);
}

Knob::Knob (ValueSpec s, Size sz, bool middle) : ValueControl (std::move (s)), knobSize (sz), isBipolar (middle) {}

void Knob::paint (juce::Graphics& g)
{
    const auto diameter = (float) knobSize;
    const auto area = getLocalBounds().toFloat().withSizeKeepingCentre (diameter, diameter);
    drawKnob (g, area, fraction(), isBipolar ? 0.5 : 0.0, arcColour, isMouseOverOrDragging(), isEnabled());

    if (modulation)
    {
        const auto radius = diameter / 2.0f - 3.6f;
        const auto angleOf = [] (double f) { return sweep * (float) (2.0 * juce::jlimit (0.0, 1.0, f) - 1.0); };
        const auto value = angleOf (fraction()), end = angleOf (modulation->to);
        juce::Path ring;
        ring.addCentredArc (area.getCentreX(), area.getCentreY(), radius, radius, 0.0f, juce::jmin (value, end), juce::jmax (value, end), true);
        g.setColour (colour::meterMid);
        g.strokePath (ring, juce::PathStrokeType (1.2f));
        if (modulation->now)
            g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (area.getCentre().getPointOnCircumference (radius, angleOf (*modulation->now))));
    }

    if (hasKeyboardFocus (false))
    {
        g.setColour (colour::on);
        g.drawEllipse (getLocalBounds().toFloat().withSizeKeepingCentre (diameter + 4.0f, diameter + 4.0f).reduced (1.0f), 1.5f);
    }
}
}
