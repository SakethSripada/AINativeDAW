#include "TapeMachine.h"
#include "dsp/devices/tape/TapeDevice.h"
#include "ui/theme/Text.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
namespace
{
using dsp::tape::Medium;

/** How far out the tape is wound on each side, as a share of the reel's radius. */
constexpr std::array<float, 2> wound { 0.80f, 0.56f };
constexpr double reelRadius = 5.25, cassetteRadius = 1.0;           // inches
}

TapeMachine::TapeMachine (ShownDevice& d)
    : DeviceDisplay (d), motion ([&d] { auto* tape = d.processor<dsp::TapeDevice>(); return tape != nullptr ? &tape->motionTap() : nullptr; })
{
    keepLayers (0.14f);
}

std::array<double, 2> TapeMachine::turnsPerSecond (Medium kind, int speed)
{
    if (kind == Medium::record) return { dsp::tape::Transport::turnHz, dsp::tape::Transport::turnHz };
    const double inches = 30.0 / std::exp2 (speed), around = juce::MathConstants<double>::twoPi * (kind == Medium::reel ? reelRadius : cassetteRadius);
    return { inches / (around * wound[0]), inches / (around * wound[1]) };
}

//==============================================================================
void TapeMachine::resized()
{
    DeviceDisplay::resized();
    columns.assign ((std::size_t) juce::jmax (1, stripArea().getWidth() / 2), {});
    next = 0;
}

bool TapeMachine::readMotion()
{
    if (columns.empty()) return false;
    const int perColumn = juce::jmax (1, juce::roundToInt (device.sampleRate() * seconds / dsp::TapeDevice::motionStep / (double) columns.size()));
    bool hasNew = false;

    for (auto& frame : motion.take())
    {
        cents = frame.left;
        if (std::abs (cents) > std::abs (current.cents)) current.cents = cents;
        current.contact = juce::jmin (current.contact, frame.right);
        if (++numInColumn < perColumn) continue;
        columns[next] = std::exchange (current, {});
        next = (next + 1) % columns.size();
        numInColumn = 0;
        hasNew = true;
    }

    return hasNew;
}

/** A motor takes a moment to get to its speed and to stop. */
void TapeMachine::turn()
{
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001, step = juce::jlimit (0.0, 0.1, now - std::exchange (lastTime, now));
    const double goal = device.workspace.transport.isPlaying() ? 1.0 : 0.0;
    pace += (goal - pace) * (1.0 - std::exp (-step / 0.12));
    if (std::abs (goal - pace) < 0.002) pace = goal;
    if (pace == 0.0) return;

    const auto speeds = turnsPerSecond (medium(), device.choice ("speed"));
    for (std::size_t i = 0; i < 2; ++i) angles[i] = std::fmod (angles[i] + step * pace * speeds[i] * std::exp2 ((double) cents / 1200.0), 1.0);
    repaint (machineArea());
}

void TapeMachine::refresh()
{
    if (readMotion()) repaint (stripArea());
    turn();

    const float now = device.workspace.transport.isPlaying() ? juce::jlimit (lowest, highest, device.meter (0) + value ("drive")) : lowest;
    const float next = juce::jmax (now, level - 0.9f);
    if (std::exchange (level, next) != next) repaint (meterArea());
    DeviceDisplay::refresh();
}

//==============================================================================
float TapeMachine::yOf (float db) const
{
    const float top = 14.0f, bottom = (float) getHeight() - (hasLabels ? 24.0f : 10.0f);
    return top + (highest - db) / (highest - lowest) * (bottom - top);
}

std::vector<DeviceDisplay::Handle> TapeMachine::handles() const
{
    const auto strip = stripArea().toFloat().reduced (hasLabels ? 14.0f : 10.0f, hasLabels ? 10.0f : 6.0f);
    const auto flutterAt = [strip] (float x) { return 100.0 * (x - strip.getX()) / strip.getWidth(); };
    const auto wowAt = [strip] (float y) { return 100.0 * (strip.getBottom() - y) / strip.getHeight(); };
    const auto driveAt = [top = yOf (highest), per = yOf (highest - 1.0f) - yOf (highest)] (float y) { return (double) (highest - (y - top) / per - usualLevel); };

    return { { "Wow and flutter", { strip.getX() + value ("flutter") * 0.01f * strip.getWidth(), strip.getBottom() - value ("wow") * 0.01f * strip.getHeight() }, { "flutter", flutterAt }, { "wow", wowAt } },
             { "Drive", { (float) meterArea().getX() + 8.0f, yOf (usualLevel + value ("drive")) }, {}, { "drive", driveAt } } };
}

TapeMachine::Turning TapeMachine::turning() const
{
    const auto area = machineArea().toFloat();
    const float middle = area.getCentreY();
    switch (medium())
    {
        case Medium::reel:
        {
            const float r = juce::jmin (area.getHeight() * 0.5f - 8.0f, area.getWidth() * 0.21f);
            return { { juce::Point<float> { area.getCentreX() - r * 1.62f, r + 7.0f }, { area.getCentreX() + r * 1.62f, r + 7.0f } }, r };
        }
        case Medium::cassette:
        {
            const float h = area.getHeight() - 20.0f, apart = h * 0.33f;
            return { { juce::Point<float> { area.getCentreX() - apart, middle - h * 0.03f }, { area.getCentreX() + apart, middle - h * 0.03f } }, h * 0.29f };
        }
        case Medium::record: break;
    }
    const float r = area.getHeight() * 0.5f - 7.0f;
    return { { juce::Point<float> { area.getCentreX() - r * 0.25f, middle }, { area.getCentreX() - r * 0.25f, middle } }, r };
}

void TapeMachine::drawGround (juce::Graphics& g)
{
    const PixelGrid grid (g);
    const auto meter = meterArea().toFloat();
    const auto strip = stripArea().toFloat();

    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.fillRect (grid.across (0.0f, strip.getY(), strip.getWidth()));
    g.fillRect (grid.down (meter.getX(), 0.0f, (float) getHeight()));
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillRect (grid.across (0.0f, strip.getCentreY(), strip.getWidth()));

    if (! hasLabels) return;
    g.setColour (color::text3);
    for (int db : { 10, 0, -10, -20, -30 })
        drawText (g, juce::String (db), TextStyle::small, { getWidth() - 27, juce::roundToInt (yOf ((float) db)) - 7, 20, 14 }, juce::Justification::centredRight);
    g.setColour (color::text2);
    drawText (g, "On tape", TextStyle::small, meterArea().removeFromBottom (18), juce::Justification::centred);
    drawText (g, "Pitch", TextStyle::small, stripArea().reduced (10, 3).removeFromTop (14));
}

//==============================================================================
void TapeMachine::drawReels (juce::Graphics& g) const
{
    const auto t = turning();
    const auto accent = device.color();
    const auto area = machineArea().toFloat();
    const float y = area.getBottom() - 9.0f, half = t.radius * 0.62f;
    const auto tape = juce::Colour (0xff6d4734).interpolatedWith (accent, 0.2f);
    const juce::Rectangle<float> heads (area.getCentreX() - half, y - 29.0f, half * 2.0f, 33.0f);

    // The tape leaves the outside of each roll, goes round a roller and past the heads.
    juce::Path way;
    way.startNewSubPath (t.centers[0].translated (-t.radius * wound[0], 0.0f));
    way.lineTo (heads.getX() - 20.0f, y - 4.0f);
    way.lineTo (heads.getRight() + 20.0f, y - 4.0f);
    way.lineTo (t.centers[1].translated (t.radius * wound[1], 0.0f));
    g.setColour (tape.brighter (0.25f));
    g.strokePath (way, juce::PathStrokeType (1.6f));

    for (std::size_t i = 0; i < 2; ++i)
    {
        const float r = t.radius;
        const auto disc = juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (t.centers[i]);
        g.setColour (juce::Colours::black.withAlpha (0.45f));
        g.fillEllipse (disc.translated (0.0f, 3.0f));
        g.setColour (juce::Colour (0xff1c1a19));
        g.fillEllipse (disc);

        const auto roll = disc.withSizeKeepingCentre (2.0f * r * wound[i], 2.0f * r * wound[i]);
        g.setGradientFill (juce::ColourGradient (tape.brighter (0.12f), roll.getTopLeft(), tape.darker (0.8f), roll.getBottomRight(), false));
        g.fillEllipse (roll);
        g.setColour (juce::Colours::black.withAlpha (0.22f));
        for (float ring = 0.38f; ring < wound[i]; ring += 0.075f) g.drawEllipse (disc.withSizeKeepingCentre (2.0f * r * ring, 2.0f * r * ring), 0.7f);
    }

    drawRaised (g, heads, { juce::Colour (0xff4a4b4d), juce::Colour (0xff2b2c2e) }, size::radiusItem);
    for (int i = 0; i < 3; ++i)
    {
        const auto head = juce::Rectangle<float> (15.0f, 21.0f).withCentre ({ heads.getCentreX() + (float) (i - 1) * heads.getWidth() * 0.3f, heads.getCentreY() + 1.0f });
        g.setGradientFill (juce::ColourGradient::horizontal (juce::Colour (0xffb9b6b0), head.getX(), juce::Colour (0xff6b6864), head.getRight()));
        g.fillRoundedRectangle (head, 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRect (head.withSizeKeepingCentre (1.0f, 15.0f));
    }
    for (float x : { heads.getX() - 20.0f, heads.getRight() + 20.0f })
    {
        g.setColour (juce::Colour (0xffa19c94));
        g.fillEllipse (juce::Rectangle<float> (11.0f, 11.0f).withCentre ({ x, y - 9.0f }));
        g.setColour (juce::Colour (0xff3a3735));
        g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre ({ x, y - 9.0f }));
    }
}

void TapeMachine::drawCassette (juce::Graphics& g) const
{
    const auto t = turning();
    const auto accent = device.color();
    const float h = machineArea().toFloat().getHeight() - 16.0f;
    const auto shell = juce::Rectangle<float> (h * 1.58f, h).withCentre (machineArea().toFloat().getCentre());
    drawRaised (g, shell, { juce::Colour (0xff3b3937), juce::Colour (0xff262423) }, 8.0f);

    const auto label = shell.reduced (h * 0.09f, h * 0.08f).withTrimmedBottom (h * 0.17f);
    fillRounded (g, label, juce::Colour (0xffe4dccb), 5.0f);
    fillRounded (g, label.withTop (label.getY() + label.getHeight() * 0.27f).withHeight (h * 0.055f), accent, 0.0f);
    g.setColour (juce::Colours::black.withAlpha (0.18f));
    g.fillRect (label.reduced (h * 0.06f, 0.0f).withTop (label.getY() + label.getHeight() * 0.16f).withHeight (1.0f));

    const auto window = juce::Rectangle<float> (h * 1.10f, h * 0.36f).withCentre ({ shell.getCentreX(), t.centers[0].y });
    drawSunk (g, window, h * 0.17f, juce::Colour (0xff141211));
    {
        const juce::Graphics::ScopedSaveState state (g);
        juce::Path inside;
        inside.addRoundedRectangle (window.reduced (2.0f), h * 0.16f);
        g.reduceClipRegion (inside);
        for (std::size_t i = 0; i < 2; ++i)
        {
            const float r = t.radius * wound[i] * 1.25f;
            g.setColour (juce::Colour (0xff5a3c2d));
            g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (t.centers[i]));
        }
    }

    // The open side at the bottom, with its holes.
    juce::Path foot;
    foot.addQuadrilateral (shell.getCentreX() - h * 0.50f, shell.getBottom() - h * 0.15f, shell.getCentreX() + h * 0.50f, shell.getBottom() - h * 0.15f, shell.getCentreX() + h * 0.56f, shell.getBottom() - 1.0f, shell.getCentreX() - h * 0.56f, shell.getBottom() - 1.0f);
    g.setColour (juce::Colour (0xff454240));
    g.fillPath (foot);
    g.setColour (juce::Colour (0xff141211));
    for (float x : { -0.36f, -0.18f, 0.18f, 0.36f }) g.fillEllipse (juce::Rectangle<float> (h * 0.055f, h * 0.055f).withCentre ({ shell.getCentreX() + x * h, shell.getBottom() - h * 0.07f }));
    for (auto p : { shell.reduced (h * 0.045f).getTopLeft(), shell.reduced (h * 0.045f).getTopRight(), shell.reduced (h * 0.045f).getBottomLeft(), shell.reduced (h * 0.045f).getBottomRight() })
        g.fillEllipse (juce::Rectangle<float> (4.0f, 4.0f).withCentre (p));
}

void TapeMachine::drawRecord (juce::Graphics& g) const
{
    const auto t = turning();
    const float r = t.radius;
    const auto middle = t.centers[0];
    const auto disc = juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (middle);
    g.setColour (juce::Colour (0xff3a3734));
    g.fillEllipse (disc.expanded (4.0f));
    g.setColour (juce::Colour (0xff111012));
    g.fillEllipse (disc);
    for (float ring = 0.42f; ring < 0.97f; ring += 0.035f)
    {
        g.setColour (juce::Colours::white.withAlpha (juce::roundToInt (ring * 1000.0f) % 4 == 0 ? 0.09f : 0.045f));
        g.drawEllipse (disc.withSizeKeepingCentre (2.0f * r * ring, 2.0f * r * ring), 0.8f);
    }

    // The light stays where it is while the record turns under it.
    for (float side : { 0.0f, juce::MathConstants<float>::pi })
    {
        juce::Path shine;
        shine.addPieSegment (disc.reduced (2.0f), side + 0.55f, side + 0.95f, 0.36f);
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.13f), middle.getPointOnCircumference (r * 0.7f, side + 0.75f), juce::Colours::white.withAlpha (0.0f), middle.getPointOnCircumference (r * 0.7f, side + 0.52f), true));
        g.fillPath (shine);
    }

    const juce::Point<float> post { middle.x + r * 1.42f, middle.y - r * 0.62f }, needle = middle.getPointOnCircumference (r * 0.72f, 2.0f), elbow { post.x - r * 0.06f, middle.y + r * 0.14f };
    juce::Path arm;
    arm.startNewSubPath (post);
    arm.lineTo (elbow);
    arm.lineTo (needle);
    g.setColour (juce::Colours::black.withAlpha (0.5f));
    g.strokePath (arm, juce::PathStrokeType (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), juce::AffineTransform::translation (2.0f, 4.0f));
    g.setColour (juce::Colour (0xffc4c0b8));
    g.strokePath (arm, juce::PathStrokeType (3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.fillEllipse (juce::Rectangle<float> (r * 0.34f, r * 0.34f).withCentre (post));
    g.setColour (juce::Colour (0xff4b4844));
    g.fillEllipse (juce::Rectangle<float> (r * 0.2f, r * 0.2f).withCentre (post));

    juce::Path shell;
    shell.addRoundedRectangle (juce::Rectangle<float> (9.0f, 17.0f).withCentre ({}), 2.0f);
    g.setColour (device.color());
    g.fillPath (shell, juce::AffineTransform::rotation (std::atan2 (needle.y - elbow.y, needle.x - elbow.x) + juce::MathConstants<float>::halfPi).translated (needle));
}

void TapeMachine::drawShape (juce::Graphics& g)
{
    switch (medium())
    {
        case Medium::reel:      drawReels (g); break;
        case Medium::cassette:  drawCassette (g); break;
        case Medium::record:    drawRecord (g); break;
    }

    if (! hasLabels) return;
    const auto line = machineArea().reduced (10, 6).removeFromTop (14);
    g.setColour (color::text3);
    drawText (g, medium() == Medium::record ? juce::String ("33 turns a minute") : toJuce (dsp::tape::speedNames[(std::size_t) device.choice ("speed")]), TextStyle::small, line, juce::Justification::centredRight);
}

//==============================================================================
void TapeMachine::drawTurning (juce::Graphics& g) const
{
    const auto t = turning();
    const auto kind = medium();
    const float full = juce::MathConstants<float>::twoPi;

    if (kind == Medium::record)
    {
        const auto middle = t.centers[0];
        const float r = t.radius, angle = (float) angles[0] * full;
        g.setColour (device.color());
        g.fillEllipse (juce::Rectangle<float> (r * 0.68f, r * 0.68f).withCentre (middle));
        g.setColour (color::ink.withAlpha (0.75f));
        juce::Path marks;
        marks.addCentredArc (middle.x, middle.y, r * 0.25f, r * 0.25f, 0.0f, angle, angle + 1.7f, true);
        marks.addCentredArc (middle.x, middle.y, r * 0.18f, r * 0.18f, 0.0f, angle + 0.2f, angle + 1.2f, true);
        g.strokePath (marks, juce::PathStrokeType (2.0f));
        g.setColour (juce::Colour (0xffd9d5cc));
        g.fillEllipse (juce::Rectangle<float> (5.0f, 5.0f).withCentre (middle));
        g.setColour (juce::Colours::white.withAlpha (0.20f));                          // a scratch that comes round again
        g.drawLine ({ middle.getPointOnCircumference (r * 0.62f, angle + 3.3f), middle.getPointOnCircumference (r * 0.88f, angle + 3.45f) }, 1.0f);
        return;
    }

    for (std::size_t i = 0; i < 2; ++i)
    {
        const auto turnedTo = juce::AffineTransform::rotation ((float) angles[i] * full).translated (t.centers[i]);
        const float r = t.radius;

        if (kind == Medium::cassette)
        {
            // A hub with six teeth on its inside.
            juce::Path hub;
            const float outer = r * 0.42f;
            hub.addEllipse (-outer, -outer, 2.0f * outer, 2.0f * outer);
            hub.addEllipse (-outer * 0.68f, -outer * 0.68f, 1.36f * outer, 1.36f * outer);
            hub.setUsingNonZeroWinding (false);
            g.setColour (juce::Colour (0xffefe9dd));
            g.fillPath (hub, turnedTo);
            juce::Path teeth;
            for (int tooth = 0; tooth < 6; ++tooth)
            {
                juce::Path one;
                one.addRectangle (-1.3f, -outer * 0.72f, 2.6f, outer * 0.30f);
                teeth.addPath (one, juce::AffineTransform::rotation (full * (float) tooth / 6.0f));
            }
            g.fillPath (teeth, turnedTo);
            continue;
        }

        // A metal flange with three windows.
        juce::Path flange;
        flange.addEllipse (-r, -r, 2.0f * r, 2.0f * r);
        for (int part = 0; part < 3; ++part)
        {
            const float from = full * (float) part / 3.0f + 0.32f, to = full * (float) (part + 1) / 3.0f - 0.32f;
            flange.addPieSegment (-r * 0.90f, -r * 0.90f, 1.8f * r, 1.8f * r, from, to, 0.42f);
        }
        flange.setUsingNonZeroWinding (false);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xffc9c4ba), t.centers[i].translated (-r * 0.7f, -r * 0.8f), juce::Colour (0xff6d6963), t.centers[i].translated (r * 0.7f, r * 0.8f), false));
        g.fillPath (flange, turnedTo);

        g.setColour (device.color());
        g.fillEllipse (juce::Rectangle<float> (r * 0.44f, r * 0.44f).withCentre (t.centers[i]));
        juce::Path keys;
        for (int part = 0; part < 3; ++part)
        {
            juce::Path one;
            one.addRoundedRectangle (-r * 0.03f, -r * 0.18f, r * 0.06f, r * 0.12f, 1.0f);
            keys.addPath (one, juce::AffineTransform::rotation (full * (float) part / 3.0f));
        }
        keys.addEllipse (-r * 0.045f, -r * 0.045f, r * 0.09f, r * 0.09f);
        g.setColour (color::ink);
        g.fillPath (keys, turnedTo);
    }
}

void TapeMachine::drawStrip (juce::Graphics& g) const
{
    const auto area = stripArea().toFloat();
    const float middle = area.getCentreY(), half = area.getHeight() * 0.5f - 2.0f;
    juce::RectangleList<float> gaps;
    juce::Path line;
    float widest = 0.0f;

    for (std::size_t i = 0; i < columns.size(); ++i)
    {
        const auto& c = columns[(next + i) % columns.size()];
        const float x = (float) i * 2.0f, y = middle - juce::jlimit (-1.0f, 1.0f, c.cents / mostCents) * half;
        if (c.contact < 0.98f) gaps.addWithoutMerging ({ x, area.getBottom() - area.getHeight() * (1.0f - c.contact), 2.0f, area.getHeight() * (1.0f - c.contact) });
        if (i == 0) line.startNewSubPath (x, y); else line.lineTo (x, y);
        widest = juce::jmax (widest, std::abs (c.cents));
    }

    g.setColour (color::reduction.withAlpha (0.40f));
    g.fillRectList (gaps);
    g.setColour (device.color().withAlpha (0.18f));
    g.strokePath (line, juce::PathStrokeType (4.0f));
    g.setColour (device.color());
    g.strokePath (line, juce::PathStrokeType (1.4f));

    if (! hasLabels) return;
    const auto text = stripArea().reduced (10, 3);
    g.setColour (color::text2);
    drawText (g, juce::String (widest, 1) + " cents off", TextStyle::small, text.withHeight (14), juce::Justification::centredRight);
    if (value ("dropouts") <= 0.0f) return;
    g.setColour (color::reduction);
    drawText (g, "Dropouts", TextStyle::small, text.withTrimmedTop (text.getHeight() - 14), juce::Justification::centredRight);
}

/** In blocks, as on the machines. From 0 dB up the tape is full and rounds off what is louder. */
void TapeMachine::drawLevel (juce::Graphics& g) const
{
    const float x = (float) meterArea().getX() + 17.0f, width = hasLabels ? 16.0f : 13.0f;
    juce::RectangleList<float> lit, hot, dark;
    for (float db = lowest; db < highest; db += 2.0f)
    {
        const float top = yOf (db + 2.0f), bottom = yOf (db);
        const juce::Rectangle<float> block (x, top + 1.0f, width, bottom - top - 1.5f);
        if (level < db + 1.0f) dark.addWithoutMerging (block); else (db >= 0.0f ? hot : lit).addWithoutMerging (block);
    }
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.fillRectList (dark);
    g.setColour (device.color());
    g.fillRectList (lit);
    g.setColour (color::meterHigh);
    g.fillRectList (hot);
}

void TapeMachine::draw (juce::Graphics& g)
{
    if (g.clipRegionIntersects (machineArea())) drawTurning (g);
    if (g.clipRegionIntersects (stripArea())) drawStrip (g);
    if (g.clipRegionIntersects (meterArea())) drawLevel (g);
}
}
