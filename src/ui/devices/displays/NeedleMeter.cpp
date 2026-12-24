#include "NeedleMeter.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
bool NeedleSwing::step (double seconds, double goal)
{
    constexpr double stiffness = 13.5, damping = 0.81;
    const double before = place;

    // In short steps, because a frame can be long compared with the swing.
    for (int left = juce::jmax (1, juce::roundToInt (seconds / 0.002)), all = left; left > 0; --left)
    {
        const double dt = seconds / all;
        speed += dt * (stiffness * stiffness * (goal - place) - 2.0 * damping * stiffness * speed);
        place += dt * speed;
    }

    if (std::abs (goal - place) < 0.004 && std::abs (speed) < 0.02) { place = goal; speed = 0.0; }
    return place != before;
}

//==============================================================================
float NeedleMeter::reach() const
{
    return juce::jmin (0.86f, std::asin (juce::jlimit (0.1f, 0.98f, (plate().getWidth() * 0.5f - 16.0f) / (radius() * 1.12f))));
}

float NeedleMeter::angleOf (float db) const
{
    return reach() * (1.0f - 2.0f * std::pow (juce::jlimit (0.0f, 1.06f, db / most), 0.66f));
}

void NeedleMeter::setFace (juce::Colour c, const juce::String& word)
{
    if (light == c && name == word) return;
    light = c;
    name = word;
    resized();
}

void NeedleMeter::refresh()
{
    DeviceDisplay::refresh();
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001, step = juce::jlimit (0.0, 0.1, now - std::exchange (lastTime, now));
    const auto around = [this]
    {
        const float angle = angleOf ((float) swing.value());
        return juce::Rectangle<float> (pivot().getPointOnCircumference (radius() * 0.15f, angle), pivot().getPointOnCircumference (radius() * 1.02f, angle)).expanded (6.0f).getSmallestIntegerContainer();
    };
    const auto before = around();
    if (swing.step (step, device.workspace.transport.isPlaying() ? juce::jlimit (0.0f, most, device.meter (meter)) : 0.0f)) { repaint (before); repaint (around()); }
}

void NeedleMeter::drawGround (juce::Graphics& g)
{
    const auto p = plate();
    const auto center = pivot();
    const float r = radius();

    // A plate lit by two lamps from below, with the shade of its frame on top.
    juce::Path shape;
    shape.addRoundedRectangle (p, 4.0f);
    g.setColour (light.interpolatedWith (juce::Colours::black, 0.30f));
    g.fillPath (shape);
    g.setGradientFill ({ light.interpolatedWith (juce::Colours::white, 0.22f), p.getCentreX(), p.getBottom() + p.getHeight() * 0.10f, light.withAlpha (0.0f), p.getCentreX(), p.getY() - p.getHeight() * 0.45f, true });
    g.fillPath (shape);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::black.withAlpha (0.32f), p.getY(), juce::Colours::transparentBlack, p.getY() + 12.0f));
    g.fillPath (shape);

    const auto ink = juce::Colour (0xff1d1812), hot = juce::Colour (0xff9c2f1c);
    const auto arc = [&] (float at, float from, float to, float thick, juce::Colour c)
    {
        juce::Path line;
        line.addCentredArc (center.x, center.y, r * at, r * at, 0.0f, angleOf (to), angleOf (from), true);
        g.setColour (c);
        g.strokePath (line, juce::PathStrokeType (thick));
    };
    arc (1.0f, 0.0f, 10.0f, 1.4f, ink);
    arc (1.0f, 10.0f, most, 1.4f, hot);
    arc (1.035f, 10.0f, most, 4.0f, hot.withAlpha (0.75f));

    const bool isLarge = p.getWidth() > 210.0f;
    for (float db = 0.0f; db <= most; db += db < 10.0f ? 1.0f : 2.0f)
    {
        const float angle = angleOf (db);
        const int whole = juce::roundToInt (db);
        const bool isMain = whole == 0 || whole == 1 || whole == 3 || whole == 5 || whole == 7 || whole == 10 || whole == 20 || (isLarge && whole == 2);
        g.setColour (db >= 10.0f ? hot : ink);
        g.drawLine ({ center.getPointOnCircumference (r, angle), center.getPointOnCircumference (r * (isMain ? 1.075f : 1.045f), angle) }, isMain ? 1.6f : 1.0f);
        if (! isMain || (! isLarge && whole == 1)) continue;
        drawText (g, juce::String (whole), isLarge ? TextStyle::strong : TextStyle::small, juce::Rectangle<int> (24, 14).withCentre (center.getPointOnCircumference (r * 1.075f + (isLarge ? 10.0f : 8.0f), angle).roundToInt()), juce::Justification::centred);
    }

    g.setColour (ink.withAlpha (0.82f));
    // Beside the needle's axis, where it never stands before them.
    const auto words = p.toNearestInt().reduced (12, 9);
    drawText (g, "dB", isLarge ? TextStyle::title : TextStyle::strong, words.withTop (words.getBottom() - (isLarge ? 32 : 16)).withHeight (18));
    if (isLarge) drawText (g, name, TextStyle::small, words.withTop (words.getBottom() - 14));
}

void NeedleMeter::draw (juce::Graphics& g)
{
    const auto p = plate();
    const auto center = pivot();
    const float r = radius(), angle = angleOf ((float) swing.value());

    {
        const juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (p.toNearestInt());
        const auto from = center.getPointOnCircumference (r * 0.15f, angle), to = center.getPointOnCircumference (r * 1.02f, angle);
        g.setColour (juce::Colours::black.withAlpha (0.20f));
        g.drawLine ({ from.translated (3.0f, 3.0f), to.translated (3.0f, 3.0f) }, 2.0f);
        g.setColour (juce::Colour (0xff15110d));
        g.drawLine ({ from, to }, 1.7f);

        // The cover of the axis.
        const auto cover = juce::Rectangle<float> (r * 0.62f, r * 0.62f).withCentre (center);
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff3a342c), cover.getY(), juce::Colour (0xff15120e), p.getBottom()));
        g.fillEllipse (cover);
    }

    // A faint light on the pane.
    juce::Path pane;
    pane.startNewSubPath (p.getX(), p.getY());
    pane.lineTo (p.getX() + p.getWidth() * 0.42f, p.getY());
    pane.lineTo (p.getX() + p.getWidth() * 0.20f, p.getBottom());
    pane.lineTo (p.getX(), p.getBottom());
    pane.closeSubPath();
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.fillPath (pane);
}
}
