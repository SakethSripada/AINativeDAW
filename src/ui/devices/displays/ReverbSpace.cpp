#include "ReverbSpace.h"
#include "dsp/control/TempoSync.h"
#include "dsp/devices/reverb/Shimmer.h"
#include <cmath>

namespace daw::ui
{
namespace
{
const juce::Colour warm { 0xffffd9b0 };
constexpr float smallest = 0.035f;                          // of what is near by; beyond that all is one point
}

double ReverbSpace::secondsUntilSilent (const ShownDevice& d, double tempo)
{
    const double predelay = d.isOn ("predelaySync") ? dsp::noteLengthBeats (d.choice ("predelayNote")) * 60.0 / tempo : d.value ("predelay") * 0.001;
    const double longest = juce::jmax (1.0, (double) d.value ("lowDecay"), dsp::reverb::Shimmer::lengthening (d.value ("shimmer") * 0.01));
    return predelay + d.value ("decay") * longest;
}

double ReverbSpace::predelay() const
{
    return device.isOn ("predelaySync") ? dsp::noteLengthBeats (device.choice ("predelayNote")) * 60.0 / tempo : value ("predelay") * 0.001;
}

juce::Point<float> ReverbSpace::reach() const
{
    const float octaves = std::log2 (value ("size") * 0.01f);
    return { (float) getWidth() * (0.60f + 0.11f * octaves), (float) getHeight() * (0.70f + 0.10f * octaves) };
}

/** What a sound has reached after this time. */
juce::Path ReverbSpace::outline (double seconds) const
{
    const float s = (float) nearness (seconds), w = reach().x * s, h = reach().y * s;
    const auto c = eye();
    juce::Path p;

    switch (mode())
    {
        case Mode::hall:
            p.startNewSubPath (c.x - w, c.y + h * floorAt);
            p.lineTo (c.x - w, c.y - h * 0.10f);
            p.cubicTo (c.x - w, c.y - h * 0.72f, c.x - w * 0.55f, c.y - h * 0.80f, c.x, c.y - h * 0.80f);
            p.cubicTo (c.x + w * 0.55f, c.y - h * 0.80f, c.x + w, c.y - h * 0.72f, c.x + w, c.y - h * 0.10f);
            p.lineTo (c.x + w, c.y + h * floorAt);
            p.closeSubPath();
            break;

        case Mode::room:
            p.addRectangle (juce::Rectangle<float>::leftTopRightBottom (c.x - w * 0.92f, c.y - h * 0.66f, c.x + w * 0.92f, c.y + h * floorAt));
            break;

        case Mode::plate:                                   // sheets of steel, hung at a slant
            p.startNewSubPath (c.x - w * 0.86f, c.y - h * 0.30f);
            p.lineTo (c.x + w * 0.62f, c.y - h * 0.74f);
            p.lineTo (c.x + w * 0.86f, c.y + h * 0.30f);
            p.lineTo (c.x - w * 0.62f, c.y + h * 0.74f);
            p.closeSubPath();
            break;

        case Mode::ambient:
        {
            // No walls at all, only rings that drift apart.
            const float drift = (float) std::sin (seconds * 5.0) * 0.05f;
            p.addEllipse (juce::Rectangle<float> (w * 1.8f, h * 1.44f).withCentre ({ c.x + w * drift, c.y - h * drift }));
            break;
        }
    }
    return p;
}

/** Highs that die sooner leave the depth warm, and a low cut-off dims the white. */
juce::Colour ReverbSpace::colorAt (double seconds) const
{
    const float brightness = juce::jlimit (0.0f, 1.0f, std::log2 (value ("highCut") / 1000.0f) / 4.0f);
    const float gone = (float) juce::jlimit (0.0, 1.0, (seconds - predelay()) / juce::jmax (0.05f, value ("decay"))) * (1.0f - value ("highDecay"));
    return device.color().interpolatedWith (juce::Colours::white, 0.08f + 0.35f * brightness).interpolatedWith (warm, 0.75f * gone);
}

void ReverbSpace::build()
{
    walls.clear();
    silentAfter = secondsUntilSilent (device, tempo);
    if (getWidth() <= 0) return;

    const bool isFrozen = device.isOn ("freeze");
    const double start = predelay(), decay = value ("decay"), longer = juce::jmax (1.0, decay / 4.0), apart = (0.36 - 0.0024 * value ("diffusion")) * longer;
    depth = 1.8 / longer;
    double at = start;
    for (int i = 0; i < 48; ++i, at += apart * (1.0 + 0.045 * i))
    {
        const double left = isFrozen ? 1.0 : 1.0 - (at - start) / decay;
        if (left <= 0.03 || nearness (at) < smallest) break;
        Wall wall { at, (float) (left * left), outline (at), {} };
        juce::PathStrokeType (juce::jmax (0.8f, 3.4f * (float) nearness (at))).createStrokedPath (wall.light, wall.outline, {}, 2.0f);
        walls.push_back (std::move (wall));
    }
}

void ReverbSpace::refresh()
{
    if (const double t = device.workspace.scene.tempoAt (device.workspace.transport.position()); std::exchange (tempo, t) != t) { build(); renewShape(); }

    const double before = std::exchange (now, juce::Time::getMillisecondCounterHiRes() * 0.001);
    const float level = device.workspace.transport.isPlaying() ? juce::jlimit (0.0f, 1.0f, 1.0f + (device.meter (0) + 3.0f) / 42.0f) : 0.0f;
    heard.add (now, level);
    if (level > 0.0f) lastSound = now;

    const bool wasLit = std::exchange (lit, now - lastSound < silentAfter);
    if (lit) risen += juce::jlimit (0.0, 0.1, now - before);
    if (lit || wasLit) repaint();
    DeviceDisplay::refresh();
}

std::vector<DeviceDisplay::Handle> ReverbSpace::handles() const
{
    const auto c = eye();
    const float edge = 12.0f, right = (float) getWidth() - edge, low = (float) getHeight() - edge;
    const double start = predelay();
    std::vector<Handle> result;

    // The wall at the side, a little into the space where it is in sight at every size.
    const double sideNear = nearness (start + 0.25 * 1.8 / depth);
    const float width = (float) getWidth(), shape = mode() == Mode::room ? 0.92f : mode() == Mode::plate ? 0.80f : mode() == Mode::ambient ? 0.90f : 1.0f;
    const juce::Point<float> wall { c.x + reach().x * shape * (float) sideNear, c.y };
    result.push_back ({ "Size", { juce::jmin (right, wall.x), wall.y },
                        { "size", [=] (float x) { return 100.0 * std::exp2 (((double) (x - c.x) / (shape * sideNear) / width - 0.60) / 0.11); } }, {}, false, false, wall });

    // Along the floor to where the sound has died.
    if (! device.isOn ("freeze"))
    {
        const auto corner = [&] (double seconds) { const auto s = (float) nearness (seconds); return juce::Point<float> (c.x - reach().x * 0.62f * s, c.y + reach().y * floorAt * s); };
        const auto end = corner (start + value ("decay"));
        const double span = reach().x * 0.62;
        result.push_back ({ "Decay", { juce::jmax (edge, end.x), juce::jmin (low, end.y) },
                            { "decay", [=, perSecond = depth] (float x) { return juce::jmax (0.1, (1.0 / juce::jlimit (0.005, 1.0, (double) (c.x - x) / span) - 1.0) / perSecond - start); } }, {}, false, false, end });
    }

    return result;
}

void ReverbSpace::drawShape (juce::Graphics& g)
{
    const auto c = eye();
    const float width = (float) getWidth(), height = (float) getHeight();
    const auto accent = device.color();

    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff0c0e16), 0.0f, juce::Colour (0xff161a2a), height));
    g.fillAll();
    juce::ColourGradient glow (warm.withAlpha (0.34f), c, accent.withAlpha (0.0f), c.translated (width * 0.42f, 0.0f), true);
    glow.addColour (0.18, juce::Colour (0xffc9b8d6).withAlpha (0.22f));
    glow.addColour (0.55, accent.withAlpha (0.10f));
    g.setGradientFill (glow);
    g.fillAll();

    if (hasFloor())
    {
        const float s = walls.empty() ? smallest : (float) nearness (walls.back().seconds), w = reach().x * (mode() == Mode::room ? 0.92f : 1.0f), h = reach().y * floorAt;
        juce::Path floor;
        floor.startNewSubPath (c.x - w, c.y + h);
        floor.lineTo (c.x - w * s, c.y + h * s);
        floor.lineTo (c.x + w * s, c.y + h * s);
        floor.lineTo (c.x + w, c.y + h);
        floor.closeSubPath();
        g.setGradientFill (juce::ColourGradient::vertical (warm.withAlpha (0.20f), c.y, accent.withAlpha (0.05f), c.y + h));
        g.fillPath (floor);
        g.setColour (accent.withAlpha (0.10f));
        for (int i = -3; i <= 3; ++i) g.drawLine (c.x + w * s * (float) i / 3.0f, c.y + h * s, c.x + w * (float) i / 3.0f, c.y + h, 1.0f);
    }

    for (auto wall = walls.rbegin(); wall != walls.rend(); ++wall)
    {
        const float s = (float) nearness (wall->seconds), e = wall->strength;
        const auto tint = colorAt (wall->seconds);
        g.setColour (tint.withAlpha (0.05f + 0.13f * e));
        g.strokePath (wall->outline, juce::PathStrokeType (juce::jmax (1.0f, 11.0f * s * e)));
        g.setColour (tint.withAlpha (0.12f + 0.74f * e));
        g.strokePath (wall->outline, juce::PathStrokeType (juce::jmax (0.7f, 2.2f * s)));
    }

    // The first echoes, on both walls and never in the same place as a wall's line.
    juce::Random random (3);
    const int points = juce::roundToInt (value ("early") * 0.6f);
    for (int i = 0; i < points; ++i)
    {
        const double at = predelay() + (0.05 + 0.75 * random.nextDouble()) * 1.8 / depth;
        const float s = (float) nearness (at), side = random.nextBool() ? 1.0f : -1.0f;
        const juce::Point<float> p { c.x + side * reach().x * s * 0.93f, c.y + reach().y * s * (-0.35f + 0.8f * random.nextFloat()) };
        drawDot (g, p, 5.2f * s + 1.4f, juce::Colours::white.withAlpha ((float) (0.75 * std::exp (-0.9 * depth * at))));
    }

    // It is darker behind what is written in the corner.
    const float shade = juce::jmin (width * 0.32f, height * 1.1f);
    juce::ColourGradient corner (juce::Colour (0xff0a0c14).withAlpha (0.92f), 0.0f, 0.0f, juce::Colour (0xff0a0c14).withAlpha (0.0f), shade, 0.0f, true);
    corner.addColour (0.5, juce::Colour (0xff0a0c14).withAlpha (0.75f));
    g.setGradientFill (corner);
    g.fillRect (0.0f, 0.0f, shade, shade);

    if (! hasLabels) return;
    float last = width;
    for (const double seconds : { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0 })
    {
        const float s = (float) nearness (seconds);
        if (walls.empty() || seconds > walls.back().seconds || seconds < predelay()) break;
        const auto text = (seconds < 1.0 ? juce::String (seconds) : juce::String (juce::roundToInt (seconds))) + " s";
        const auto box = juce::Rectangle<float> (textWidth (text, TextStyle::small) + 12.0f, 16.0f).withCentre ({ c.x + reach().x * s, juce::jmin (height - 12.0f, c.y + reach().y * floorAt * s + 2.0f) });
        if (box.getRight() > width - 6.0f) continue;
        if (box.getRight() > last) break;                   // too close together that far back
        last = box.getX();
        fillRounded (g, box, juce::Colour (0xff0c0d0f).withAlpha (0.72f), size::radiusItem);
        g.setColour (seconds < 1.5 ? color::text2 : color::text3);
        drawText (g, text, TextStyle::small, box.toNearestInt(), juce::Justification::centred);
    }
}

/** Voices of the tail that rise out of the depth, or sink for an octave down, and fade as the next round takes over. */
void ReverbSpace::drawShimmer (juce::Graphics& g) const
{
    const float amount = value ("shimmer") * 0.01f;
    if (amount <= 0.0f) return;

    const auto interval = (dsp::reverb::Interval) device.choice ("shimmerPitch");
    const float direction = interval == dsp::reverb::Interval::octaveDown ? 1.0f : -1.0f, height = interval == dsp::reverb::Interval::fifthUp ? 0.34f : interval == dsp::reverb::Interval::twoOctavesUp ? 0.75f : 0.52f;
    const float tone = juce::jlimit (0.0f, 1.0f, std::log2 (value ("shimmerTone") / 800.0f) / 4.3f);
    const auto tint = juce::Colour (0xffffc98f).interpolatedWith (juce::Colour (0xffe9f3ff), tone);

    juce::Random random (11);
    const int voices = 6 + juce::roundToInt (42.0f * amount);
    for (int i = 0; i < voices; ++i)
    {
        const double at = predelay() + (0.15 + 2.2 * random.nextDouble()) * 1.8 / depth;
        const float s = (float) nearness (at), across = random.nextFloat() * 1.7f - 0.85f, speed = 0.10f + 0.10f * random.nextFloat();
        const float way = (float) std::fmod (random.nextDouble() + risen * speed, 1.0), light = std::sin (way * juce::MathConstants<float>::pi);
        const float x = eye().x + across * reach().x * s, from = eye().y + reach().y * s * 0.30f, y = from + direction * way * height * (float) getHeight() * (0.45f + 0.55f * s);
        const float length = 5.0f + 26.0f * s * light, thick = 0.8f + 1.5f * s;

        g.setColour (tint.withAlpha (0.16f * light * (0.4f + 0.6f * amount)));
        g.fillEllipse (juce::Rectangle<float> (thick * 6.0f, length + 8.0f).withCentre ({ x, y }));
        drawPill (g, juce::Rectangle<float> (thick, length).withCentre ({ x, y }), tint.withAlpha (0.8f * light * (0.4f + 0.6f * amount)));
    }
}

void ReverbSpace::draw (juce::Graphics& g)
{
    // Movement in the tail lets the lit walls sway, by two pixels at most.
    const float swing = value ("modulationDepth") * 0.02f, rate = value ("modulationRate");
    if (lit)
        for (auto& wall : walls)
        {
            const float level = heard.at (wall.seconds) * wall.strength;
            if (level < 0.06f) continue;
            const float sway = swing * std::sin (juce::MathConstants<float>::twoPi * rate * (float) risen + (float) wall.seconds * 4.0f);
            g.setColour (colorAt (wall.seconds).interpolatedWith (juce::Colours::white, 0.6f).withAlpha (0.85f * level));
            g.fillPath (wall.light, juce::AffineTransform::translation (sway, sway * 0.4f));
        }

    drawShimmer (g);

    const bool isFrozen = device.isOn ("freeze");
    const auto text = isFrozen ? juce::String ("Held") : (silentAfter < 9.95 ? juce::String (silentAfter, 1) : juce::String (juce::roundToInt (silentAfter))) + " s";
    g.setColour (juce::Colours::white);
    if (! hasLabels) return drawText (g, text, TextStyle::title, { 12, 8, 120, 20 });
    drawText (g, text, TextStyle::readout, { 18, 12, 160, 24 });
    g.setColour (juce::Colours::white.withAlpha (0.6f));
    drawText (g, isFrozen ? "until Freeze is off" : "until it is silent", TextStyle::small, { 18, 37, 160, 14 });
}
}
