#include "Knob.h"

namespace daw::ui
{
namespace
{
constexpr float sweep = juce::MathConstants<float>::pi * 0.75f;     // to either side of twelve o'clock

float angleOf (double fraction)     { return sweep * (float) (2.0 * juce::jlimit (0.0, 1.0, fraction) - 1.0); }

/** The measures of a knob of a given diameter. */
struct Measures
{
    explicit Measures (float d) : isSmall (d < 26.0f), stroke (isSmall ? 2.1f : d > 40.0f ? 3.4f : 2.6f), radius (d / 2.0f - stroke / 2.0f), body (radius - stroke / 2.0f - (isSmall ? 1.9f : 2.6f)) {}
    bool isSmall;
    float stroke, radius, body;
};

void strokeArc (juce::Graphics& g, juce::Point<float> centre, float radius, float from, float to, float width)
{
    // One path is reused, because knobs are redrawn on every step of a drag.
    static thread_local juce::Path path;
    path.clear();
    path.addCentredArc (centre.x, centre.y, radius, radius, 0.0f, from, to, true);
    g.strokePath (path, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

juce::Rectangle<float> circle (juce::Point<float> centre, float radius)     { return juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (centre); }

/** Everything that stays while the value moves: the track, a soft contact shade and the lit body. */
void drawBody (juce::Graphics& g, juce::Rectangle<float> area, const Measures& m, bool isHovered, bool isEnabled)
{
    const auto centre = area.getCentre();
    if (! isEnabled) g.beginTransparencyLayer (0.75f);

    g.setColour (colour::deep);
    strokeArc (g, centre, m.radius, -sweep, sweep, m.stroke);
    g.setColour (juce::Colours::black.withAlpha (0.22f));
    g.fillEllipse (circle (centre.translated (0.0f, 1.6f), m.body + 0.5f));
    g.setColour (juce::Colours::black.withAlpha (0.30f));
    g.fillEllipse (circle (centre.translated (0.0f, 0.8f), m.body + 0.4f));

    const auto lit = [&] (juce::uint32 c) { return juce::Colour (c).interpolatedWith (juce::Colours::white, isHovered ? 0.07f : 0.0f); };
    const auto top = lit (isEnabled ? 0xff565b61 : 0xff3a3d41), bottom = lit (isEnabled ? 0xff383c40 : 0xff2f3235);
    g.setGradientFill (juce::ColourGradient::vertical (top, centre.y - m.body, bottom, centre.y + m.body));
    g.fillEllipse (circle (centre, m.body));
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::white.withAlpha (0.22f), centre.y - m.body, juce::Colours::white.withAlpha (0.02f), centre.y + m.body));
    g.drawEllipse (circle (centre, m.body - 0.5f), 1.0f);

    if (! isEnabled) g.endTransparencyLayer();
}
}

void drawKnob (juce::Graphics& g, juce::Rectangle<float> area, double fraction, double arcFrom, juce::Colour arc, bool isHovered, bool isEnabled)
{
    const PixelGrid grid (g);
    const Measures m (area.getWidth());
    area = grid.snapped (area);
    const auto centre = area.getCentre();

    drawCached (g, grid, ImageCache::Kind::knob, area, { isHovered, isEnabled }, [&] (juce::Graphics& to, juce::Rectangle<float> r) { drawBody (to, r, m, isHovered, isEnabled); });

    const auto from = angleOf (arcFrom), angle = angleOf (fraction);

    if (std::abs (fraction - arcFrom) > 0.001)
    {
        g.setColour (isEnabled ? arc : colour::textOff);
        strokeArc (g, centre, m.radius, juce::jmin (from, angle), juce::jmax (from, angle), m.stroke);
    }

    static thread_local juce::Path pointer;
    pointer.clear();
    pointer.startNewSubPath (centre.getPointOnCircumference (m.body * 0.42f, angle));
    pointer.lineTo (centre.getPointOnCircumference (m.body - 2.0f, angle));
    g.setColour (isEnabled ? shade::onFace.top : colour::text3);
    g.strokePath (pointer, juce::PathStrokeType (m.isSmall ? 1.7f : 2.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

Knob::Knob (ValueSpec s, Size sz, bool middle) : ValueControl (std::move (s)), knobSize (sz), isBipolar (middle)   { setHasFocusOutline (true); }

FocusShape::Shape Knob::focusShape() const
{
    const int diameter = (int) knobSize;
    return { getLocalBounds().withSizeKeepingCentre (diameter, diameter), (float) diameter / 2.0f };
}

void Knob::paint (juce::Graphics& g)
{
    const auto diameter = (float) knobSize;
    const auto area = getLocalBounds().toFloat().withSizeKeepingCentre (diameter, diameter);
    drawKnob (g, area, fraction(), isBipolar ? 0.5 : 0.0, arcColour, isMouseOverOrDragging(), isEnabled());

    const Measures m (diameter);
    const auto drawRing = [&, radius = m.radius - m.stroke - 0.1f] (double from, double to, std::optional<double> now)
    {
        g.setColour (colour::meterMid);
        strokeArc (g, area.getCentre(), radius, angleOf (juce::jmin (from, to)), angleOf (juce::jmax (from, to)), 1.2f);
        if (now) g.fillEllipse (circle (area.getCentre().getPointOnCircumference (radius, angleOf (*now)), 2.0f));
    };

    if (modulation) drawRing (fraction(), modulation->to, modulation->now);
    if (const auto& moved = getMovement()) drawRing (moved->from, moved->to, moved->now);
    if (isAutomated()) drawAutomationMark (g, area.getCentre().translated (0.0f, m.radius));
}
}
