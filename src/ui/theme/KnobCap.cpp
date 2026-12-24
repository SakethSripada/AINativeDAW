#include "KnobCap.h"

namespace daw::ui
{
namespace
{
constexpr float pi = juce::MathConstants<float>::pi, turn = 2.0f * pi;
constexpr int hollows = 9, steps = 20;
constexpr float stepAngle = turn / (float) (hollows * steps);

juce::Colour rgb (juce::uint32 c)                               { return juce::Colour (0xff000000 | c); }
juce::Colour white (float alpha)                                { return juce::Colours::white.withAlpha (alpha); }
juce::Colour black (float alpha)                                { return juce::Colours::black.withAlpha (alpha); }
juce::Colour lighter (juce::Colour c, float by)                 { return c.interpolatedWith (juce::Colours::white, by); }
juce::Colour darker (juce::Colour c, float by)                  { return c.interpolatedWith (juce::Colours::black, by); }
juce::Rectangle<float> circle (juce::Point<float> c, float r)   { return juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c); }

/** Draws round shapes about one center, lit from above. */
struct Lathe
{
    juce::Graphics& g;
    juce::Point<float> center;

    void light (juce::Colour top, juce::Colour bottom, float r) const   { g.setGradientFill (juce::ColourGradient::vertical (top, center.y - r, bottom, center.y + r)); }
    void disc (float r, juce::Colour top, juce::Colour bottom) const    { light (top, bottom, r); g.fillEllipse (circle (center, r)); }
    void rim (float r, juce::Colour top, juce::Colour bottom) const     { light (top, bottom, r); g.drawEllipse (circle (center, r - 0.5f), 1.0f); }

    void wedge (float r, float middle, float half, juce::Colour c) const
    {
        juce::Path p;
        p.addPieSegment (circle (center, r), middle - half, middle + half, 0.0f);
        g.setColour (c);
        g.fillPath (p);
    }
};

void drawMetal (const Lathe& at, float r)
{
    at.disc (r, rgb (0xf1f2f2), rgb (0x6f7579));
    at.disc (r - 1.2f, rgb (0xc9cdd0), rgb (0x868c91));
    const float inner = r * 0.8f;
    at.disc (inner, rgb (0x8f959a), rgb (0xd2d6d8));
    at.disc (inner - 1.0f, rgb (0xcfd3d5), rgb (0xa3a9ad));

    // Turned metal shines in two directions.
    at.wedge (inner - 1.0f, 1.02f, 0.42f, white (0.34f));
    at.wedge (inner - 1.0f, 1.02f + pi, 0.42f, white (0.30f));
    at.wedge (inner - 1.0f, 2.47f, 0.3f, black (0.10f));
    at.wedge (inner - 1.0f, 2.47f + pi, 0.3f, black (0.10f));
    at.g.setColour (black (0.07f));
    for (float ring = inner - 3.0f; ring > 3.0f; ring -= 2.2f) at.g.drawEllipse (circle (at.center, ring), 0.5f);
}

void drawScallop (const Lathe& at, float r, float angle)
{
    juce::Path edge;
    constexpr int points = hollows * 14;
    for (int i = 0; i < points; ++i)
    {
        const float t = (float) i / (float) points * turn, reach = r * (1.05f - 0.13f * std::pow (0.5f + 0.5f * std::cos (t * (float) hollows), 3.0f));
        const auto p = at.center.getPointOnCircumference (reach, t + angle);
        if (i == 0) edge.startNewSubPath (p); else edge.lineTo (p);
    }
    edge.closeSubPath();

    at.light (rgb (0x4b4542), rgb (0x171514), r);
    at.g.fillPath (edge);
    at.light (white (0.30f), white (0.02f), r);
    at.g.strokePath (edge, juce::PathStrokeType (1.0f));
    at.disc (r * 0.74f, rgb (0x211e1c), rgb (0x3b3633));
    at.disc (r * 0.74f - 1.0f, rgb (0x35302d), rgb (0x292523));
}
}

int capStep (Cap cap, float angle)
{
    if (cap != Cap::scallop) return 0;
    const int step = juce::roundToInt (angle / stepAngle) % steps;
    return step < 0 ? step + steps : step;
}

float angleOfStep (int step)        { return (float) step * stepAngle; }

void drawCapBody (juce::Graphics& g, juce::Point<float> center, float r, float angle, const CapLook& look)
{
    const Lathe at { g, center };
    if (! look.isEnabled) g.beginTransparencyLayer (0.55f);

    if (look.cap != Cap::halo)
        for (const auto& [below, grown, dark] : { std::tuple (0.16f, 1.03f, 0.22f), std::tuple (0.08f, 1.02f, 0.32f) })
        {
            g.setColour (black (dark));
            g.fillEllipse (circle (center.translated (0.0f, r * below), r * grown));
        }

    switch (look.cap)
    {
        case Cap::slate:
            at.disc (r, rgb (0x5b6066), rgb (0x34383c));
            at.disc (r - juce::jmax (1.4f, r * 0.09f), rgb (0x4a4f54), rgb (0x3c4044));
            at.rim (r, white (0.26f), white (0.02f));
            break;
        case Cap::metal:
            drawMetal (at, r);
            break;
        case Cap::bone:
            at.disc (r, rgb (0xfffaf0), rgb (0xb7a888));
            at.disc (r - juce::jmax (1.2f, r * 0.08f), rgb (0xefe6d3), rgb (0xd8cbb0));
            at.disc (r * 0.62f, rgb (0xd9ccb1), rgb (0xefe7d5));
            break;
        case Cap::scallop:
            drawScallop (at, r, angle);
            break;
        case Cap::candy:
            at.disc (r, lighter (look.accent, 0.45f), darker (look.accent, 0.30f));
            at.disc (r - 1.3f, lighter (look.accent, 0.13f), darker (look.accent, 0.09f));
            break;
        case Cap::halo:
            g.setGradientFill ({ look.accent.withAlpha (look.isEnabled ? 0.20f : 0.04f), center.translated (0.0f, r * -0.2f), look.accent.withAlpha (0.05f), center.translated (r, r * -0.2f), true });
            g.fillEllipse (circle (center, r));
            at.rim (r, look.accent.withAlpha (0.30f), look.accent.withAlpha (0.30f));
            break;
        case Cap::disc:
            at.disc (r, rgb (0x4a5058), rgb (0x2b2f35));
            at.disc (r - 1.0f, rgb (0x30353c), rgb (0x363c44));
            break;
    }

    if (look.isHovered)
    {
        g.setColour (white (0.07f));
        g.fillEllipse (circle (center, r));
    }

    if (! look.isEnabled) g.endTransparencyLayer();
}

void drawCapPointer (juce::Graphics& g, juce::Point<float> center, float r, float angle, const CapLook& look)
{
    const float width = juce::jmax (1.7f, r * 0.09f);

    // One path is reused, because knobs are redrawn on every step of a drag.
    const auto line = [&] (float from, float to, float thickness, juce::Colour c)
    {
        static thread_local juce::Path pointer;
        pointer.clear();
        pointer.startNewSubPath (center.getPointOnCircumference (from, angle));
        pointer.lineTo (center.getPointOnCircumference (to, angle));
        g.setColour (look.isEnabled ? c : c.withMultipliedAlpha (0.55f));
        g.strokePath (pointer, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };

    const auto dot = [&] (float radius, juce::Colour c)
    {
        g.setColour (look.isEnabled ? c : color::textOff);
        g.fillEllipse (circle (center.getPointOnCircumference (r * 0.66f, angle), radius));
    };

    switch (look.cap)
    {
        case Cap::slate:    return line (r * 0.45f, r - juce::jmin (2.4f, r * 0.2f), width, color::select);
        case Cap::metal:    return line (r * 0.336f, r * 0.8f - 1.5f, width * 1.15f, rgb (0x17181a));
        case Cap::bone:     return line (r * 0.30f, r - juce::jmin (3.0f, r * 0.22f), width * 1.1f, rgb (0x4a2f1c));
        case Cap::scallop:  return line (r * 0.18f, r * 0.93f, width * 1.25f, rgb (0xf6e7cf));
        case Cap::candy:    return line (r * 0.40f, r - juce::jmin (3.0f, r * 0.22f), width * 1.2f, color::ink);
        case Cap::halo:     return dot (juce::jmax (2.0f, r * 0.12f), juce::Colours::white);
        case Cap::disc:     return dot (juce::jmax (2.0f, r * 0.13f), look.accent);
    }
}
}
