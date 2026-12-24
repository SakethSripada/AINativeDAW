#include "CabinetDisplay.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
namespace
{
constexpr float twoPi = juce::MathConstants<float>::twoPi;
constexpr float scoopShare = 0.16f;                             // of a turn, to each side
constexpr double restAfter = 12.0;                              // seconds; the drum has reached a new speed by then

const juce::Colour wood (0xff4a3222), woodLight (0xff6a4a33), inside (0xff0b0a0a), metal (0xff9aa0a6);

/** How straight something that points one way looks at the viewer, who stands at 0. */
float facing (float turns)                      { return std::cos (turns * twoPi); }

/** From the front one stands a little to the side, so that a horn that points straight ahead still looks like one. */
constexpr float standsAside = 0.09f;

void fillWood (juce::Graphics& g, juce::Rectangle<float> r, float radius)
{
    g.setGradientFill (juce::ColourGradient::vertical (woodLight, r.getY(), wood, r.getBottom()));
    g.fillRoundedRectangle (r, radius);
    g.setColour (juce::Colours::white.withAlpha (0.14f));
    g.fillRect (r.reduced (radius, 0.0f).withHeight (1.0f));
}
}

CabinetDisplay::CabinetDisplay (ShownDevice& d) : DeviceDisplay (d)     { keepLayers (0.10f, false); }

void CabinetDisplay::resized()
{
    DeviceDisplay::resized();
    const auto all = getLocalBounds().toFloat();
    const float height = all.getHeight();
    auto rest = all;
    cabinet = {};

    if (all.getWidth() > height * 1.15f)
    {
        cabinet = rest.removeFromLeft (all.getWidth() * 0.43f).reduced (height > 220.0f ? 22.0f : 12.0f, height > 220.0f ? 18.0f : 10.0f);
        cabinet.removeFromBottom (height > 220.0f ? 14.0f : 0.0f);
        const auto open = cabinet.reduced (cabinet.getWidth() * 0.055f, cabinet.getWidth() * 0.05f);
        const float shelf = open.getHeight() * 0.10f;
        upper = open.withHeight ((open.getHeight() - shelf) * 0.48f);
        lower = open.withTop (upper.getBottom() + shelf);
    }

    // The microphones go to both sides and to the front, so the top of the cabinet stands above the middle.
    radius = juce::jmin (height * 0.235f, rest.getWidth() * 0.26f);
    const float above = radius * 1.17f + (height > 220.0f ? 24.0f : 4.0f);
    reach = juce::jmax (16.0f, juce::jmin (rest.getWidth() * 0.5f - 15.0f, height - above - 24.0f) - nearestMicrophone());
    middle = { rest.getCentreX(), above + juce::jmax (4.0f, (height - above - nearestMicrophone() - reach - 20.0f) * 0.5f) };
}

void CabinetDisplay::refresh()
{
    DeviceDisplay::refresh();

    const double now = secondsNow();
    std::array<float, numMeters> next;
    for (std::size_t i = 0; i < next.size(); ++i) next[i] = device.meter (i);
    const bool hasNotes = notes.update (device, now);
    const int choice = device.choice ("speed"), before = std::exchange (chosen, choice);
    const bool isOther = (before >= 0 && choice != before) || next[chosenSpeed] != turning[chosenSpeed];     // by hand, or by the wheel
    if (isOther || hasNotes || device.workspace.transport.isPlaying()) movesUntil = now + restAfter;
    if (now >= movesUntil || std::exchange (turning, next) == next) return;

    if (hasFront()) for (auto& part : { upper.reduced (0.0f, upper.getHeight() * 0.10f), drum() }) repaint (part.getSmallestIntegerContainer());
    repaint (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (middle).getSmallestIntegerContainer());
    for (float side : { -1.0f, 1.0f }) repaint (juce::Rectangle<float> (30.0f, 30.0f).withCentre (microphone (side)).getSmallestIntegerContainer());
}

juce::Point<float> CabinetDisplay::fromAbove (float turns, float far) const
{
    return middle + juce::Point<float> (std::sin (turns * twoPi), std::cos (turns * twoPi)) * far;
}

/** They stand on an arc in front of the cabinet, up to opposite sides of it. */
juce::Point<float> CabinetDisplay::microphone (float side) const
{
    return fromAbove (side * value ("width") * 0.01f * 0.25f, nearestMicrophone() + value ("distance") * 0.01f * reach);
}

std::vector<DeviceDisplay::Handle> CabinetDisplay::handles() const
{
    // Around the cabinet opens the pair, and away from it moves both back.
    const auto valuesAt = [m = middle, nearest = nearestMicrophone(), far = reach] (juce::Point<float> p)
    {
        const auto away = p - m;
        const float angle = std::atan2 (std::abs (away.x), away.y) / juce::MathConstants<float>::halfPi;
        return juce::Point<double> (juce::jlimit (0.0, 100.0, 100.0 * (double) angle), juce::jlimit (0.0, 100.0, 100.0 * (double) ((away.getDistanceFromOrigin() - nearest) / far)));
    };
    return { { .name = "Right microphone", .at = microphone (1.0f), .x = { "width", {} }, .y = { "distance", {} }, .valuesAt = valuesAt },
             { .name = "Left microphone", .at = microphone (-1.0f), .x = { "width", {} }, .y = { "distance", {} }, .valuesAt = valuesAt } };
}

//==============================================================================
void CabinetDisplay::drawGround (juce::Graphics& g)
{
    const bool isLarge = getHeight() > 220;

    if (hasFront())
    {
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillEllipse (cabinet.withTop (cabinet.getBottom() - 6.0f).withHeight (12.0f).expanded (6.0f, 0.0f));
        fillWood (g, cabinet, 5.0f);

        for (auto& part : { upper, lower })
        {
            g.setColour (inside);
            g.fillRoundedRectangle (part, 4.0f);
            g.setGradientFill (juce::ColourGradient::vertical (device.color().withAlpha (0.02f), part.getY(), device.color().withAlpha (0.13f), part.getBottom()));
            g.fillRoundedRectangle (part, 4.0f);
            g.setColour (juce::Colours::black.withAlpha (0.6f));
            g.drawRoundedRectangle (part, 4.0f, 1.5f);
        }

        // The drum is round and only its scoop is seen to turn, which draw() does.
        const auto body = drum();
        juce::ColourGradient round (juce::Colour (0xff1b1a1a), body.getX(), 0.0f, juce::Colour (0xff191818), body.getRight(), 0.0f, false);
        round.addColour (0.42, juce::Colour (0xff565452));
        g.setGradientFill (round);
        g.fillRoundedRectangle (body, 3.0f);
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        for (float y : { body.getY() + 4.0f, body.getBottom() - 5.0f }) g.fillRect (body.getX() + 3.0f, y, body.getWidth() - 6.0f, 1.0f);

        // The slots in the shelf between them, behind which the lows and highs part.
        const auto shelf = juce::Rectangle<float>::leftTopRightBottom (upper.getX(), upper.getBottom(), upper.getRight(), lower.getY());
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        for (int i = 0; i < 9; ++i)
            g.fillRoundedRectangle (juce::Rectangle<float> (shelf.getWidth() * 0.07f, 3.0f).withCentre ({ shelf.getX() + shelf.getWidth() * ((float) i + 1.0f) / 10.0f, shelf.getCentreY() }), 1.5f);
    }

    // From above: how far the microphones can go, and the cabinet's top.
    for (float share : { 0.0f, 0.5f, 1.0f })
    {
        juce::Path arc;
        const float far = nearestMicrophone() + share * reach;
        arc.addCentredArc (middle.x, middle.y, far, far, 0.0f, juce::MathConstants<float>::halfPi, juce::MathConstants<float>::pi * 1.5f, true);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.strokePath (arc, juce::PathStrokeType (1.0f));
    }

    fillWood (g, juce::Rectangle<float> (radius * 2.34f, radius * 2.34f).withCentre (middle), 6.0f);
    g.setColour (inside);
    g.fillEllipse (juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (middle));

    if (! isLarge) return;
    g.setColour (color::text2);
    drawText (g, "From above", TextStyle::small, { juce::roundToInt (middle.x) - 60, juce::roundToInt (middle.y - radius * 1.17f) - 20, 120, 14 }, juce::Justification::centred);
}

/** From where the sound comes out to each microphone. */
void CabinetDisplay::drawPaths (juce::Graphics& g) const
{
    for (float side : { -1.0f, 1.0f })
    {
        const auto place = microphone (side);
        const auto edge = middle + (place - middle) * (radius / juce::jmax (1.0f, middle.getDistanceFrom (place)));
        const std::array<float, 2> dashes { 3.0f, 3.0f };
        g.setColour (device.color().withAlpha (0.40f));
        g.drawDashedLine ({ edge, place }, dashes.data(), 2, 1.0f);
    }
}

void CabinetDisplay::draw (juce::Graphics& g)
{
    if (hasFront())
    {
        within (g, drum(), [&] { drawDrum (g); });
        within (g, upper, [&] { drawHorn (g); });
    }

    within (g, juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (middle), [&] { drawFromAbove (g); });
    drawPaths (g);
    for (float side : { -1.0f, 1.0f }) within (g, juce::Rectangle<float> (30.0f, 44.0f).withCentre (microphone (side)), [&] { drawMicrophone (g, side); });
}

/** Two mouths on one axis. Sound comes out of the first; the other only keeps the balance. */
void CabinetDisplay::drawHorn (juce::Graphics& g) const
{
    const auto center = upper.getCentre();
    const float mouth = upper.getHeight() * 0.33f, far = upper.getWidth() * 0.5f - mouth * 0.55f - 4.0f;

    g.setColour (metal.withAlpha (0.55f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (center.x - 2.5f, center.y, center.x + 2.5f, upper.getBottom()));

    // The one in front covers the other.
    const std::array<float, 2> ends { turning[hornTurns] + standsAside, turning[hornTurns] + standsAside + 0.5f };
    const std::size_t behind = facing (ends[0]) < facing (ends[1]) ? 0 : 1;

    for (const auto i : { behind, 1 - behind })
    {
        const bool isOpen = i == 0;
        const float front = facing (ends[i]), x = center.x + std::sin (ends[i] * twoPi) * far, depth = 0.88f + 0.12f * front;
        const float high = mouth * depth, wide = juce::jmax (high * 0.14f, high * std::abs (front));
        const auto tint = isOpen ? device.color() : metal.darker (0.25f);

        juce::Path bell;
        const float throat = 6.0f, bend = center.x + (x - center.x) * 0.62f;
        bell.startNewSubPath (center.x, center.y - throat);
        bell.quadraticTo (bend, center.y - throat * 1.2f, x, center.y - high);
        bell.lineTo (x, center.y + high);
        bell.quadraticTo (bend, center.y + throat * 1.2f, center.x, center.y + throat);
        bell.closeSubPath();
        g.setGradientFill (juce::ColourGradient::vertical (tint.interpolatedWith (juce::Colours::white, 0.20f).darker (0.5f * (1.0f - depth) * 4.0f), center.y - high, tint.darker (1.1f), center.y + high));
        g.fillPath (bell);

        const auto rim = juce::Rectangle<float> (wide * 2.0f, high * 2.0f).withCentre ({ x, center.y });
        g.setColour (front > 0.0f ? inside.interpolatedWith (tint, isOpen ? 0.22f : 0.08f) : tint.darker (0.75f));
        g.fillEllipse (rim);
        if (front > 0.0f)
        {
            // One looks into it: the wall gets darker toward the throat, which lies on the side of the axis.
            const auto throatAt = rim.getCentre().translated ((center.x - x) * 0.30f, 0.0f);
            juce::ColourGradient deep (inside, throatAt, tint.interpolatedWith (inside, 0.35f), throatAt.translated (0.0f, high), true);
            deep.addColour (0.22, inside);
            g.setGradientFill (deep);
            g.fillEllipse (rim);
        }
        g.setColour (tint.interpolatedWith (juce::Colours::white, 0.25f));
        g.drawEllipse (rim, 1.4f);
    }

    g.setGradientFill (juce::ColourGradient::vertical (metal, center.y - 9.0f, metal.darker (0.9f), center.y + 9.0f));
    g.fillEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (center));
}

/** A closed drum with a scoop on one side, which is seen while it comes past the front. */
void CabinetDisplay::drawDrum (juce::Graphics& g) const
{
    const auto body = drum();

    // Each column of the front is a part of the turn.
    const float half = body.getWidth() * 0.5f - 1.0f;
    float from = 2.0f, to = -2.0f;
    for (int i = -60; i <= 60; ++i)
    {
        const float x = (float) i / 60.0f, away = std::asin (x) / twoPi - turning[drumTurns] - standsAside;
        if (std::abs (away - std::round (away)) > scoopShare) continue;
        from = juce::jmin (from, x);
        to = juce::jmax (to, x);
    }

    if (to > from)
    {
        const auto scoop = juce::Rectangle<float>::leftTopRightBottom (body.getCentreX() + from * half, body.getY() + body.getHeight() * 0.16f, body.getCentreX() + to * half, body.getBottom() - body.getHeight() * 0.16f);
        g.setGradientFill (juce::ColourGradient::vertical (inside, scoop.getY(), inside.interpolatedWith (device.color(), 0.60f), scoop.getBottom()));

        // Cut into a round side, so its edges are bent.
        juce::Path opening;
        const float sag = 7.0f * scoop.getWidth() / juce::jmax (1.0f, body.getWidth());
        opening.startNewSubPath (scoop.getTopLeft());
        opening.quadraticTo (scoop.getCentreX(), scoop.getY() + 2.0f * sag, scoop.getRight(), scoop.getY());
        opening.lineTo (scoop.getBottomRight());
        opening.quadraticTo (scoop.getCentreX(), scoop.getBottom() + 2.0f * sag, scoop.getX(), scoop.getBottom());
        opening.closeSubPath();
        g.fillPath (opening);
        g.setColour (device.color().withAlpha (0.75f));
        g.strokePath (opening, juce::PathStrokeType (1.2f));
    }
}

void CabinetDisplay::drawFromAbove (juce::Graphics& g) const
{
    const auto arcAt = [this] (float turns, float share, float far)
    {
        juce::Path arc;
        arc.addCentredArc (middle.x, middle.y, far, far, 0.0f, juce::MathConstants<float>::pi - (turns + share) * twoPi, juce::MathConstants<float>::pi - (turns - share) * twoPi, true);
        return arc;
    };

    // Where the drum lets the lows out, around the horn.
    g.setColour (device.color().withAlpha (0.42f));
    g.strokePath (arcAt (turning[drumTurns], scoopShare, radius * 0.90f), juce::PathStrokeType (radius * 0.12f));

    const float turns = turning[hornTurns];
    const auto cone = [&] (float direction, float far, float open)
    {
        juce::Path path;
        path.startNewSubPath (fromAbove (direction + 0.25f, 3.0f));
        path.quadraticTo (fromAbove (direction + open * 0.35f, far * 0.6f), fromAbove (direction + open, far));
        path.lineTo (fromAbove (direction - open, far));
        path.quadraticTo (fromAbove (direction - open * 0.35f, far * 0.6f), fromAbove (direction - 0.25f, 3.0f));
        path.closeSubPath();
        return path;
    };
    g.setColour (metal.darker (0.6f));
    g.fillPath (cone (turns + 0.5f, radius * 0.70f, 0.055f));
    g.setColour (device.color());
    g.fillPath (cone (turns, radius * 0.74f, 0.07f));
    drawDot (g, middle, radius * 0.22f, metal);
}

/** It lights up while the horn points at it. */
void CabinetDisplay::drawMicrophone (juce::Graphics& g, float side) const
{
    const auto place = microphone (side);
    const float straight = juce::jmax (0.0f, facing (turning[hornTurns] - side * value ("width") * 0.01f * 0.25f));
    const float light = std::round (straight * straight * straight * 12.0f) / 12.0f;       // in steps, because each is a picture of its own
    drawDot (g, place, 24.0f, device.color().withAlpha (0.10f + 0.45f * light));
    drawDot (g, place, 12.0f, juce::Colour (0xff24262a));
    g.setColour (color::text);
    const bool areTogether = microphone (1.0f).getDistanceFrom (microphone (-1.0f)) < 14.0f;
    if (areTogether && side < 0.0f) return;
    drawText (g, areTogether ? "L R" : side < 0.0f ? "L" : "R", TextStyle::tiny, juce::Rectangle<int> (24, 12).withCentre ((place + juce::Point<float> (0.0f, 14.0f)).roundToInt()), juce::Justification::centred);
}
}
