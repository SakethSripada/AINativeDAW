#include "StrikeDisplay.h"
#include "ui/theme/DeviceSurface.h"

/** What each instrument looks like, where its surface is and what of it moves. */
namespace daw::ui
{
using dsp::mallet::Shape;

namespace
{
enum Model { marimba, vibraphone, xylophone, glockenspiel, kalimba, musicBox, tubularBells, churchBell, glass, steelDrum, harp, nylon, steelString, zither, violin };

const juce::Colour steel (0xffc3c9cf), darkSteel (0xff565d64), rosewood (0xff9b4f35), brass (0xffcfa24e), pine (0xffb98a55);

juce::Colour materialOf (int model)
{
    switch (model)
    {
        case marimba:       return rosewood;
        case vibraphone:    return juce::Colour (0xffc9b98e);
        case xylophone:     return juce::Colour (0xff7a3b2c);
        case tubularBells:  return brass;
        case churchBell:    return juce::Colour (0xffa97b3c);
        case glass:         return juce::Colour (0xffa9d2dc);
        default:            return steel;
    }
}

juce::ColourGradient shaded (juce::Colour c, float top, float bottom)       { return juce::ColourGradient::vertical (c.interpolatedWith (juce::Colours::white, 0.28f), top, c.darker (0.7f), bottom); }

void fillShaded (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour c, float radius)
{
    g.setGradientFill (shaded (c, r.getY(), r.getBottom()));
    g.fillRoundedRectangle (r, radius);
}

/** From the crown (0) to the lip (1), how far down the side of a bell is. */
float bellSide (float x)
{
    if (x <= 0.50f) return 0.16f * (1.0f - std::sqrt (juce::jmax (0.0f, 1.0f - juce::square (x / 0.50f))));
    if (x <= 0.66f) return 0.16f + (x - 0.50f) / 0.16f * 0.54f;
    return 0.70f + 0.30f * (1.0f - std::pow (1.0f - (x - 0.66f) / 0.34f, 1.8f));
}

/** The lowest way in which a bar bends that is free at both ends, for -1 to 1: 1 in the middle, and still where the cords are. */
float bend (float x)                { return 1.0f - 3.28f * x * x + 0.62f * x * x * x * x; }
}

bool StrikeDisplay::hasTubes() const
{
    const int model = device.choice ("model");
    return model == marimba || model == vibraphone;
}

bool StrikeDisplay::stands() const
{
    const int model = device.choice ("model");
    return model == churchBell || model == glass;
}

juce::Rectangle<float> StrikeDisplay::movingArea() const
{
    const float u = unit(), y = bodyY(), left = middle() - reach(), right = middle() + reach();
    const auto between = [&] (float up, float down) { return juce::Rectangle<float>::leftTopRightBottom (left - 10.0f * u, y - up * u, right + 18.0f * u, y + down * u); };
    switch (shape())
    {
        case Shape::freeBar:    return between (38.0f, 30.0f);
        case Shape::fixedBar:   return between (22.0f, 14.0f);
        case Shape::string:     return between (25.0f, 25.0f);
        case Shape::round:      break;
    }
    return stands() ? between (30.0f, 0.0f).withBottom (scene.getBottom() - 16.0f) : between (26.0f, 62.0f);
}

float StrikeDisplay::surfaceAt (float x) const
{
    if (device.choice ("model") != churchBell) return bodyY() - (isString() ? 6.0f : 10.0f) * unit();
    return bodyY() + bellSide (juce::jlimit (0.0f, 1.0f, std::abs (x - middle()) / reach())) * (scene.getBottom() - 34.0f - bodyY());
}

juce::Rectangle<float> StrikeDisplay::body() const
{
    const float bottom = stands() ? scene.getBottom() - 30.0f : bodyY() + (device.choice ("model") == steelDrum ? 56.0f : 18.0f) * unit();
    return juce::Rectangle<float>::leftTopRightBottom (middle() - reach(), bodyY() - 16.0f * unit(), middle() + reach(), bottom);
}

//==============================================================================
/** The tubes under a bar, and in those of a vibraphone the fans that turn. */
void StrikeDisplay::drawTubes (juce::Graphics& g) const
{
    const float u = unit(), top = bodyY() + 20.0f * u, bottom = scene.getBottom() - 20.0f;
    const juce::Rectangle<float> tube (middle() - 24.0f * u, top, 48.0f * u, bottom - top);
    juce::ColourGradient round (darkSteel.darker (0.8f), tube.getX(), 0.0f, darkSteel.darker (0.9f), tube.getRight(), 0.0f, false);
    round.addColour (0.35, darkSteel.brighter (0.2f));
    g.setGradientFill (round);
    g.fillRoundedRectangle (tube, 3.0f * u);
    g.setColour (juce::Colour (0xff0b0b0c));
    g.fillEllipse (tube.withHeight (9.0f * u).translated (0.0f, -4.5f * u));

    if (const float depth = value ("motorDepth") * 0.01f; depth > 0.0f)
    {
        const float open = std::abs ((float) std::cos (juce::MathConstants<double>::twoPi * now.fan));
        g.setColour (device.color().withAlpha (0.45f + 0.4f * depth));
        g.fillEllipse (juce::Rectangle<float> (42.0f * u, juce::jmax (1.5f, 9.0f * u * open)).withCentre ({ middle(), top }));
    }
}

void StrikeDisplay::drawBar (juce::Graphics& g) const
{
    const int model = device.choice ("model");
    const float u = unit(), y = bodyY(), left = middle() - reach(), right = middle() + reach(), thick = (model == glockenspiel ? 7.0f : 11.0f) * u, back = 20.0f * u, lean = 14.0f * u;
    const auto material = materialOf (model);
    if (hasTubes()) drawTubes (g);

    // A rail under each of the still places.
    for (float side : { -0.55f, 0.55f })
    {
        const float x = middle() + side * reach();
        fillShaded (g, { x - 6.0f * u, y + thick + 1.0f * u, 12.0f * u, 12.0f * u }, juce::Colour (0xff4a3a2e), 2.0f * u);
    }

    const auto edge = [&] (float x) { return y + now.offset * 9.0f * u * bend ((x - middle()) / reach()); };
    juce::Path top, front;
    top.startNewSubPath (left, edge (left));
    front.startNewSubPath (left, edge (left));
    constexpr int steps = 24;
    for (int i = 1; i <= steps; ++i) { const float x = left + (right - left) * (float) i / steps; top.lineTo (x, edge (x)); front.lineTo (x, edge (x)); }
    for (int i = steps; i >= 0; --i)
    {
        const float x = left + (right - left) * (float) i / steps;
        top.lineTo (x + lean, edge (x) - back);

        // A wooden bar is cut out from below, which tunes its overtones.
        const float in = 1.0f - juce::jmin (1.0f, std::abs (x - middle()) / (reach() * 0.45f)), arch = model == marimba ? 0.62f : model == xylophone ? 0.40f : 0.0f;
        front.lineTo (x, edge (x) + thick * (1.0f - arch * in * in * (3.0f - 2.0f * in)));
    }
    top.closeSubPath();
    front.closeSubPath();

    g.setGradientFill (juce::ColourGradient::vertical (material.interpolatedWith (juce::Colours::white, 0.08f), y - back, material.interpolatedWith (juce::Colours::white, 0.32f), y));
    g.fillPath (top);
    g.setGradientFill (shaded (material.darker (0.25f), y, y + thick));
    g.fillPath (front);
    g.setColour (juce::Colours::white.withAlpha (0.30f));
    g.drawLine (left, edge (left), right, edge (right), now.swing > 0.01f ? 0.0f : 1.0f);

    g.setColour (juce::Colour (0xff1a1512));
    for (float side : { -0.55f, 0.55f })
        g.fillEllipse (juce::Rectangle<float> (9.0f * u, 5.0f * u).withCentre ({ middle() + side * reach() + lean * 0.5f, edge (middle() + side * reach()) - back * 0.5f }));
}

/** Held at the left and free at the right, with its neighbors behind. */
void StrikeDisplay::drawTine (juce::Graphics& g) const
{
    const bool isBox = device.choice ("model") == kalimba;
    const float u = unit(), y = bodyY(), left = middle() - reach(), right = middle() + reach();
    const juce::Rectangle<float> box (left - 8.0f * u, y + 14.0f * u, right - left + 4.0f * u, 32.0f * u);

    fillShaded (g, box, isBox ? pine : brass.darker (0.35f), 4.0f * u);
    if (isBox)
    {
        g.setColour (juce::Colour (0xff20150d));
        g.fillEllipse (juce::Rectangle<float> (58.0f * u, 12.0f * u).withCentre (box.getCentre()));
    }

    const float held = left + reach() * 0.22f, bridge = left + reach() * 0.42f;
    for (int i = 4; i >= 0; --i)
    {
        const float up = (float) i * 8.0f * u, shorter = (float) i * 0.05f * reach(), end = right - 4.0f * u - shorter;
        const auto lift = [&] (float x) { return i > 0 || x < bridge ? 0.0f : now.offset * 13.0f * u * juce::square ((x - bridge) / (end - bridge)); };
        juce::Path tine;
        tine.startNewSubPath (left + 6.0f * u + up, y - up + 2.0f * u);
        for (int s = 0; s <= 12; ++s) { const float x = held + (end - held) * (float) s / 12.0f; tine.lineTo (x + up, y - up - 4.0f * u + lift (x)); }
        g.setColour (i == 0 ? device.color().interpolatedWith (juce::Colours::white, 0.30f) : steel.withAlpha (0.42f - 0.07f * (float) i));
        g.strokePath (tine, juce::PathStrokeType ((i == 0 ? 5.0f : 4.0f) * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    fillShaded (g, { held - 5.0f * u, y - 14.0f * u, 12.0f * u, 28.0f * u }, darkSteel, 3.0f * u);
    fillShaded (g, { bridge - 4.0f * u, y - 3.0f * u, 8.0f * u, 18.0f * u }, darkSteel, 2.0f * u);
}

void StrikeDisplay::drawTubularBell (juce::Graphics& g) const
{
    const auto material = materialOf (tubularBells);
    const float u = unit(), y = bodyY(), wide = reach();
    for (float side : { -0.8f, 0.8f })
    {
        g.setColour (color::text3);
        g.drawLine (middle() + side * wide, scene.getY() + 6.0f, middle() + side * wide, y, 1.2f);
    }
    const auto tube = juce::Rectangle<float> (2.0f * wide, 22.0f * u).withCentre ({ middle(), y + 4.0f * u + now.offset * 3.0f * u });
    fillShaded (g, tube, material, 4.0f * u);
    fillShaded (g, tube.withLeft (tube.getRight() - 16.0f * u).expanded (0.0f, 2.0f * u), material.darker (0.2f), 3.0f * u);
    g.setColour (juce::Colour (0xff0c0c0d));
    g.fillEllipse (juce::Rectangle<float> (8.0f * u, 18.0f * u).withCentre ({ tube.getX() + 4.0f * u, tube.getCentreY() }));
}

void StrikeDisplay::drawBell (juce::Graphics& g) const
{
    const auto material = materialOf (churchBell);
    const float u = unit(), top = bodyY(), high = scene.getBottom() - 34.0f - top;

    // The lip goes wide and narrow in turn, and the crown stays as it is.
    const auto at = [&] (float x) { const float down = bellSide (std::abs (x)); return juce::Point<float> (middle() + x * (reach() + now.offset * 6.0f * u * down), top + down * high); };
    juce::Path side;
    side.startNewSubPath (at (-1.0f));
    for (int i = -39; i <= 40; ++i) side.lineTo (at ((float) i / 40.0f));
    side.closeSubPath();

    g.setColour (material.darker (0.6f));
    g.drawEllipse (juce::Rectangle<float> (20.0f * u, 16.0f * u).withCentre ({ middle(), top - 5.0f * u }), 4.0f * u);
    fillShaded (g, juce::Rectangle<float> (15.0f * u, 15.0f * u).withCentre ({ middle(), top + high + 2.0f * u }), darkSteel, 7.5f * u);

    juce::ColourGradient round (material.darker (0.9f), middle() - reach(), 0.0f, material.darker (1.1f), middle() + reach(), 0.0f, false);
    round.addColour (0.36, material.interpolatedWith (juce::Colours::white, 0.38f));
    round.addColour (0.55, material);
    g.setGradientFill (round);
    g.fillPath (side);

    // Rings that were turned into it, bent as one sees them from a little above.
    for (float x : { 0.53f, 0.55f, 0.72f, 0.94f })
    {
        const auto left = at (-x), right = at (x);
        juce::Path ring;
        ring.startNewSubPath (left);
        ring.quadraticTo (middle(), left.y + 9.0f * u, right.x, right.y);
        g.setColour (juce::Colours::black.withAlpha (0.30f));
        g.strokePath (ring, juce::PathStrokeType (1.2f));
    }
}

void StrikeDisplay::drawRound (juce::Graphics& g) const
{
    const int model = device.choice ("model");
    if (model == tubularBells) return drawTubularBell (g);
    if (model == churchBell) return drawBell (g);

    // The rim goes wide and narrow in turn.
    const auto material = materialOf (model);
    const bool isGlass = model == glass;
    const float u = unit(), half = reach() + now.offset * 5.0f * u, top = bodyY();
    juce::Path side;
    side.startNewSubPath (middle() - half, top);

    if (isGlass)
    {
        const float foot = scene.getBottom() - 28.0f, bowl = top + (foot - top) * 0.62f, stem = 2.5f * u;
        side.cubicTo (middle() - half * 1.12f, top + (bowl - top) * 0.75f, middle() - half * 0.55f, bowl, middle() - stem, bowl + 4.0f * u);
        side.lineTo (middle() - stem, foot - 4.0f * u);
        side.quadraticTo (middle() - stem, foot, middle() - reach() * 0.62f, foot + 2.0f * u);
        side.lineTo (middle() + reach() * 0.62f, foot + 2.0f * u);
        side.quadraticTo (middle() + stem, foot, middle() + stem, foot - 4.0f * u);
        side.lineTo (middle() + stem, bowl + 4.0f * u);
        side.cubicTo (middle() + half * 0.55f, bowl, middle() + half * 1.12f, top + (bowl - top) * 0.75f, middle() + half, top);
    }
    else side.cubicTo (middle() - half * 0.9f, top + 66.0f * u, middle() + half * 0.9f, top + 66.0f * u, middle() + half, top);
    side.closeSubPath();

    const float opacity = isGlass ? 0.50f : 1.0f;
    juce::ColourGradient round (material.darker (0.8f).withAlpha (opacity), middle() - reach(), 0.0f, material.darker (0.9f).withAlpha (opacity), middle() + reach(), 0.0f, false);
    round.addColour (0.30, material.interpolatedWith (juce::Colours::white, 0.35f).withAlpha (opacity));
    g.setGradientFill (round);
    g.fillPath (side);
    if (isGlass)
    {
        g.setColour (material.withAlpha (0.55f));
        g.strokePath (side, juce::PathStrokeType (1.2f));
    }

    const auto rim = juce::Rectangle<float> (half * 2.0f, (isGlass ? 20.0f : 30.0f) * u).withCentre ({ middle(), top });
    g.setColour (material.darker (1.6f).withAlpha (isGlass ? 0.45f : 1.0f));
    g.fillEllipse (rim);
    g.setColour (material.interpolatedWith (juce::Colours::white, 0.40f));
    g.drawEllipse (rim, 1.8f * u);

    if (model != steelDrum) return;
    for (int i = 0; i < 6; ++i)
    {
        const float a = juce::MathConstants<float>::twoPi * ((float) i + 0.5f) / 6.0f;
        g.setColour (material.withAlpha (0.65f));
        g.drawEllipse (juce::Rectangle<float> (half * 0.42f, 8.0f * u).withCentre ({ middle() + std::sin (a) * half * 0.64f, top + std::cos (a) * 9.0f * u }), 1.2f);
    }
}

/** What the string is on, from above for guitar and violin and from the side for the others. */
void StrikeDisplay::drawSoundbox (juce::Graphics& g) const
{
    const int model = device.choice ("model");
    const float u = unit(), y = bodyY(), left = middle() - reach(), right = middle() + reach();
    const juce::Colour ebony (0xff1c110a);

    if (model == nylon || model == steelString || model == violin)
    {
        // The body on the right, narrower at its waist, and the neck to the left.
        const bool isViolin = model == violin;
        const auto wood = isViolin ? juce::Colour (0xffa9552b) : model == nylon ? juce::Colour (0xffc08a4a) : juce::Colour (0xffb5763c);
        const float end = right + 20.0f * u, start = middle() - reach() * (isViolin ? 0.22f : 0.10f), length = end - start, wide = (isViolin ? 42.0f : 52.0f) * u;
        juce::Path shell;
        for (float side : { -1.0f, 1.0f })
        {
            const auto at = [&] (float along, float across) { return juce::Point<float> (start + length * along, y + side * wide * across); };
            shell.startNewSubPath (at (0.0f, 0.0f));
            shell.cubicTo (at (0.0f, 0.62f), at (0.12f, 0.80f), at (0.24f, 0.78f));
            shell.cubicTo (at (0.36f, 0.76f), at (0.36f, 0.52f), at (0.46f, 0.55f));
            shell.cubicTo (at (0.54f, 0.58f), at (0.52f, 1.0f), at (0.74f, 1.0f));
            shell.cubicTo (at (0.94f, 1.0f), at (1.0f, 0.60f), at (1.0f, 0.0f));         // left open, so that no line runs along the middle
        }
        g.setGradientFill (shaded (wood, y - wide, y + wide * 1.6f));
        g.fillPath (shell);
        g.setColour (wood.darker (0.9f));
        g.strokePath (shell, juce::PathStrokeType (1.4f));

        g.setColour (ebony);
        if (isViolin)
            for (float side : { -1.0f, 1.0f })
            {
                juce::Path f;
                const float x = start + length * 0.50f, c = y + side * wide * 0.36f;
                f.startNewSubPath (x - 20.0f * u, c + side * 1.0f * u);
                f.cubicTo (x - 16.0f * u, c - side * 8.0f * u, x + 16.0f * u, c + side * 10.0f * u, x + 20.0f * u, c + side * 1.0f * u);
                g.strokePath (f, juce::PathStrokeType (2.2f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                for (float dot : { -20.0f, 20.0f }) g.fillEllipse (juce::Rectangle<float> (5.0f * u, 5.0f * u).withCentre ({ x + dot * u, c + side * 2.0f * u }));
            }
        else
        {
            const auto hole = juce::Rectangle<float> (34.0f * u, 34.0f * u).withCentre ({ start + length * 0.38f, y });
            g.fillEllipse (hole);
            g.setColour (brass.withAlpha (0.8f));
            g.drawEllipse (hole.expanded (3.0f * u), 1.6f);
        }

        fillShaded (g, juce::Rectangle<float>::leftTopRightBottom (left - 14.0f * u, y - 9.0f * u, start + length * (isViolin ? 0.30f : 0.22f), y + 9.0f * u), juce::Colour (0xff3a261a), 2.0f * u);
        if (! isViolin)
        {
            g.setColour (brass.withAlpha (0.55f));
            for (float x = left + 16.0f * u; x < start + length * 0.20f; x += 17.0f * u) g.fillRect (x, y - 8.0f * u, 1.2f, 16.0f * u);
        }
    }
    else if (model == harp)
    {
        // Lying on its side: the neck bends over strings that get shorter, down to the soundboard.
        const juce::Colour wood (0xffc49a5a);
        for (int i = 1; i <= 6; ++i)
        {
            const float up = (float) i * 8.0f * u, in = (float) i * reach() * 0.11f;
            g.setColour (steel.withAlpha (0.50f - 0.05f * (float) i));
            g.drawLine (left + in * 0.45f, y - up, right - in * 1.35f, y - up, 1.2f);
        }
        juce::Path frame;
        frame.startNewSubPath (left - 6.0f * u, y + 22.0f * u);
        frame.quadraticTo (left - 2.0f * u, y - 26.0f * u, left + reach() * 0.34f, y - 58.0f * u);
        frame.quadraticTo (middle() + reach() * 0.12f, y - 66.0f * u, right + 6.0f * u, y + 6.0f * u);
        g.setColour (wood.darker (0.75f));
        g.strokePath (frame, juce::PathStrokeType (11.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (wood);
        g.strokePath (frame, juce::PathStrokeType (7.0f * u, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        fillShaded (g, { left - 14.0f * u, y + 14.0f * u, right - left + 28.0f * u, 26.0f * u }, wood, 8.0f * u);
    }
    else
    {
        // A long hollow log with more strings behind, each on a bridge of its own.
        const juce::Colour wood (0xff6d3f28);
        fillShaded (g, { left - 24.0f * u, y + 16.0f * u, right - left + 48.0f * u, 26.0f * u }, wood, 12.0f * u);
        for (int i = 4; i >= 1; --i)
        {
            const float up = (float) i * 6.0f * u, x = middle() + (float) (i - 2) * reach() * 0.24f;
            g.setColour (steel.withAlpha (0.45f - 0.06f * (float) i));
            g.drawLine (left, y - up + 2.0f * u, right, y - up + 2.0f * u, 1.1f);
            juce::Path bridge;
            bridge.addTriangle (x - 6.0f * u, y + 16.0f * u, x + 6.0f * u, y + 16.0f * u, x, y - up + 2.0f * u);
            g.setColour (juce::Colour (0xffd8ccb4).withAlpha (0.55f));
            g.fillPath (bridge);
        }
    }

    // Between nut and bridge.
    for (float x : { left, right })
    {
        juce::Path bridge;
        bridge.addTriangle (x - 8.0f * u, y + 15.0f * u, x + 8.0f * u, y + 15.0f * u, x, y - 1.0f * u);
        g.setGradientFill (shaded (juce::Colour (0xffd8ccb4), y, y + 15.0f * u));
        g.fillPath (bridge);
    }
}

/** Pulled out of its line where the finger is, over what drawSoundbox() draws. */
void StrikeDisplay::drawString (juce::Graphics& g) const
{
    const int model = device.choice ("model");
    const float u = unit(), y = bodyY(), left = middle() - reach(), right = middle() + reach(), at = xAt (value ("position") * 0.01f);

    // At rest it is held by the finger. Let go, the corner runs along the string; drawn is the shape between its limits.
    const bool isMoving = now.swing > 0.004f;
    const float pull = isMoving ? 17.0f * u * now.swing : 10.0f * u;
    const auto line = [&] (float height)
    {
        juce::Path path;
        path.startNewSubPath (left, y);
        if (isMoving) path.quadraticTo (middle(), y - 2.0f * height, right, y);
        else { path.lineTo (at, y - height); path.lineTo (right, y); }
        return path;
    };
    if (isMoving)
    {
        auto area = line (pull);
        area.addPath (line (-pull));
        g.setColour (device.color().withAlpha (0.22f));
        g.fillPath (area);
    }
    const float width = (model == nylon || model == harp ? 2.8f : 1.8f) * u;
    g.setColour (device.color().withAlpha (0.22f));
    g.strokePath (line (isMoving ? pull * now.offset / juce::jmax (0.001f, now.swing) : pull), juce::PathStrokeType (width * 3.0f, juce::PathStrokeType::curved));
    g.setColour (device.color().interpolatedWith (juce::Colours::white, 0.35f));
    g.strokePath (line (isMoving ? pull * now.offset / juce::jmax (0.001f, now.swing) : pull), juce::PathStrokeType (width, juce::PathStrokeType::curved));
}

/** Yarn while it is soft and bare plastic when it is hard, on its stick; for strings a pick. */
void StrikeDisplay::drawMallet (juce::Graphics& g) const
{
    const float u = unit(), hard = value ("hardness") * 0.01f, blow = std::sin (now.blow * juce::MathConstants<float>::halfPi);
    const bool isHeld = currentHandle().isNotEmpty();
    auto at = head();
    const float size = (30.0f - 11.0f * hard) * u, touch = surfaceAt (at.x) - size * 0.5f;
    at.y += (touch - at.y) * blow;

    if (isString())
    {
        juce::Path pick;
        const float wide = (13.0f - 5.0f * hard) * u, high = 26.0f * u;
        pick.startNewSubPath (at.x, at.y + high * 0.6f);
        pick.quadraticTo (at.x - wide * 1.2f, at.y - high * 0.2f, at.x - wide, at.y - high * 0.45f);
        pick.quadraticTo (at.x, at.y - high * 0.75f, at.x + wide, at.y - high * 0.45f);
        pick.quadraticTo (at.x + wide * 1.2f, at.y - high * 0.2f, at.x, at.y + high * 0.6f);
        g.setGradientFill (shaded (juce::Colour (0xffd9a58a).interpolatedWith (juce::Colour (0xff35383c), hard), at.y - high * 0.6f, at.y + high * 0.6f));
        g.fillPath (pick);
        drawHandle (g, at.translated (0.0f, -high * 0.12f), color::select, isHeld ? 9.0f : 7.0f);
        return;
    }

    const juce::Point<float> end (at.x + 96.0f * u, at.y - (stands() ? 14.0f : 22.0f) * u);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawLine ({ at.translated (0.0f, 2.0f), end.translated (0.0f, 2.0f) }, 4.5f * u);
    g.setColour (juce::Colour (0xffcfae7d));
    g.drawLine ({ at, end }, 3.6f * u);

    const auto ball = juce::Rectangle<float> (size, size).withCentre (at);
    const auto tint = juce::Colour (0xffb8473c).interpolatedWith (juce::Colour (0xffe9e4d8), hard);
    g.setGradientFill ({ tint.interpolatedWith (juce::Colours::white, 0.35f), ball.getX() + size * 0.35f, ball.getY() + size * 0.25f, tint.darker (0.7f), ball.getX() + size * 0.35f, ball.getY() + size * 1.1f, true });
    g.fillEllipse (ball);
    if (hard <= 0.6f)
    {
        const juce::Graphics::ScopedSaveState state (g);
        juce::Path round;
        round.addEllipse (ball);
        g.reduceClipRegion (round);
        g.setColour (juce::Colours::black.withAlpha (0.22f));
        for (float d = -size; d < size; d += 3.2f * u) g.drawLine (at.x + d, ball.getY(), at.x + d + size * 0.5f, ball.getBottom(), 0.8f);
    }
    drawHandle (g, at, color::select, isHeld ? 9.0f : 7.0f);
}
}
