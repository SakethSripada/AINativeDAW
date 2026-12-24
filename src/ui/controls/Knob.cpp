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
    explicit Measures (float d)
        : stroke (d < 30.0f ? 2.2f : d < 44.0f ? 2.8f : d < 60.0f ? 3.4f : 4.6f), radius ((d - stroke) / 2.0f),
          body (radius - stroke / 2.0f - (d < 30.0f ? 1.8f : d < 60.0f ? 2.8f : 4.2f)), isLarge (d >= 56.0f) {}

    float stroke, radius, body;
    bool isLarge;
};

void strokeArc (juce::Graphics& g, juce::Point<float> center, float radius, float from, float to, float width, bool hasRoundEnds = true)
{
    // One path is reused, because knobs are redrawn on every step of a drag.
    static thread_local juce::Path path;
    path.clear();
    path.addCentredArc (center.x, center.y, radius, radius, 0.0f, from, to, true);
    g.strokePath (path, juce::PathStrokeType (width, juce::PathStrokeType::curved, hasRoundEnds ? juce::PathStrokeType::rounded : juce::PathStrokeType::butt));
}

juce::Rectangle<float> circle (juce::Point<float> center, float radius)     { return juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (center); }

}

void drawKnob (juce::Graphics& g, juce::Rectangle<float> area, double fraction, double arcFrom, juce::Colour arc, bool isHovered, bool isEnabled, Cap cap)
{
    const PixelGrid grid (g);
    const Measures m (area.getWidth());
    area = grid.snapped (area);
    const auto center = area.getCentre();
    const auto from = angleOf (arcFrom), angle = angleOf (fraction);
    const CapLook look { cap, arc, isHovered, isEnabled };

    // Of the color only what shows it, so that knobs of other devices share the picture.
    const bool showsAccent = cap == Cap::candy || cap == Cap::halo;
    const auto step = capStep (cap, angle);
    drawCached (g, grid, ImageCache::Kind::knob, area, { (juce::uint32) cap, isHovered, isEnabled, showsAccent ? arc.getARGB() : 0, (juce::uint32) step }, [&] (juce::Graphics& to, juce::Rectangle<float> r)
    {
        to.setColour (color::deep);
        strokeArc (to, r.getCentre(), m.radius, -sweep, sweep, m.stroke);
        drawCapBody (to, r.getCentre(), m.body, angleOfStep (step), look);
    });

    if (std::abs (fraction - arcFrom) > 0.001)
    {
        const auto lit = isEnabled ? arc : color::textOff;
        const auto start = juce::jmin (from, angle), end = juce::jmax (from, angle);

        if (m.isLarge)
        {
            g.setColour (lit.withAlpha (0.16f));
            strokeArc (g, center, m.radius - m.stroke * 0.2f, start, end, m.stroke * 1.4f, false);
        }

        g.setColour (lit);
        strokeArc (g, center, m.radius, start, end, m.stroke);
    }

    drawCapPointer (g, center, m.body, angle, look);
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
    drawKnob (g, area, fraction(), isBipolar ? 0.5 : 0.0, arcColor, isMouseOverOrDragging(), isEnabled(), cap);

    const Measures m (diameter);
    const auto drawRing = [&, radius = m.radius - m.stroke - 0.1f] (double from, double to, std::optional<double> now)
    {
        g.setColour (color::modulation);
        strokeArc (g, area.getCentre(), radius, angleOf (juce::jmin (from, to)), angleOf (juce::jmax (from, to)), 1.2f);
        if (now) g.fillEllipse (circle (area.getCentre().getPointOnCircumference (radius, angleOf (*now)), 2.0f));
    };

    if (modulation) drawRing (fraction(), modulation->to, modulation->now);
    if (const auto& moved = getMovement()) drawRing (moved->from, moved->to, moved->now);
    if (isAutomated()) drawAutomationMark (g, area.getCentre().translated (0.0f, m.radius));
}
}
