#include "StrikeDisplay.h"
#include "ui/theme/DeviceSurface.h"

namespace daw::ui
{
using dsp::mallet::Shape;

namespace
{
constexpr float leastSwing = 0.003f;                            // that can be seen
constexpr double blowSeconds = 0.18, shownHertz = 6.0;          // slow enough to be seen
}

void StrikeDisplay::resized()
{
    DeviceDisplay::resized();
    auto area = getLocalBounds().toFloat();
    tones = area.removeFromRight (area.getWidth() * 0.36f).reduced (12.0f, 10.0f);
    scene = area;
}

void StrikeDisplay::refresh()
{
    DeviceDisplay::refresh();
    notes.update (device, secondsNow());
    const auto before = std::exchange (now, movement());
    if (before == now) return;

    repaint (movingArea().getSmallestIntegerContainer());
    if (before.blow == now.blow) return;
    const float u = unit();
    const auto at = head();
    repaint (juce::Rectangle<float>::leftTopRightBottom (at.x - 20.0f * u, at.y - 56.0f * u, at.x + 104.0f * u, surfaceAt (at.x)).getSmallestIntegerContainer());
}

float StrikeDisplay::xAt (float position) const
{
    return shape() == Shape::fixedBar ? middle() + reach() * (-0.45f + 1.35f * position) : middle() + reach() * 0.94f * position;
}

float StrikeDisplay::positionAt (float x) const
{
    const float at = (x - middle()) / reach();
    return juce::jlimit (0.0f, 1.0f, shape() == Shape::fixedBar ? (at + 0.45f) / 1.35f : at / 0.94f);
}

juce::Point<float> StrikeDisplay::head() const
{
    return { xAt (value ("position") * 0.01f), bodyY() - (lowestLift + value ("hardness") * liftRange()) * unit() };
}

std::vector<DeviceDisplay::Handle> StrikeDisplay::handles() const
{
    const float u = unit();
    Handle h { isString() ? "Finger" : "Mallet", head(),
               { "position", [this] (float x) { return 100.0 * (double) positionAt (x); } },
               { "hardness", [from = bodyY(), u, range = liftRange()] (float y) { return juce::jlimit (0.0, 100.0, (double) (((from - y) / u - lowestLift) / range)); } } };
    h.isDrawn = false;                              // but by the mallet, which moves away from it
    return { std::move (h) };
}

//==============================================================================
StrikeDisplay::Movement StrikeDisplay::movement() const
{
    Movement m;
    const auto* note = notes.latest();
    if (note == nullptr) return m;

    const auto& build = dsp::mallet::buildOf (device.choice ("model"));
    const double natural = isString() ? build.seconds : (double) build.modes[0].seconds, seconds = juce::jlimit (0.15, 6.0, natural * value ("decay") * 0.01 * std::exp2 (-build.shorter * (note->key - 60) / 12.0));
    const double stop = device.isOn ("ring") ? 0.0 : note->sinceRelease / (value ("release") * 0.001);
    m.swing = note->velocity * (float) (std::exp (-2.5 * note->age / seconds) * std::exp (-4.0 * stop));
    if (m.swing < leastSwing) m.swing = 0.0f;
    m.offset = m.swing * (float) std::cos (juce::MathConstants<double>::twoPi * shownHertz * note->age);
    m.blow = note->age < blowSeconds ? (float) (1.0 - note->age / blowSeconds) : 0.0f;
    if (hasTubes() && value ("motorDepth") > 0.0f && m.swing > 0.0f) m.fan = note->age * value ("motorRate") * 0.5;
    return m;
}

void StrikeDisplay::drawGround (juce::Graphics& g)
{
    g.setColour (juce::Colours::white.withAlpha (0.10f));
    g.fillRect (PixelGrid (g).down (scene.getRight(), 12.0f, (float) getHeight() - 24.0f));
    g.setColour (color::text2);
    drawText (g, "Tones of a note", TextStyle::small, tones.withHeight (14.0f).toNearestInt());
}

void StrikeDisplay::drawShape (juce::Graphics& g)
{
    if (isString()) drawSoundbox (g);
    drawSpectrum (g, tones.withTrimmedTop (18.0f));
    auto words = tones.toNearestInt().withHeight (14);
    g.setColour (device.color());
    drawText (g, "Ring", TextStyle::small, words.removeFromRight (28), juce::Justification::centredRight);
    g.setColour (color::text2);
    drawText (g, "Attack", TextStyle::small, words.removeFromRight (44), juce::Justification::centredRight);

    // From the middle to the end.
    const float y = scene.getBottom() - 9.0f, from = xAt (0.0f), to = xAt (1.0f);
    const PixelGrid grid (g);
    g.setColour (juce::Colours::white.withAlpha (0.16f));
    g.fillRect (grid.across (from, y, to - from));
    for (float share : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f }) g.fillRect (grid.down (from + (to - from) * share, y - 3.0f, 6.0f));
    g.setColour (color::text2);
    if (scene.getHeight() > 160.0f)
    {
        drawText (g, shape() == Shape::fixedBar ? "Bridge" : "Middle", TextStyle::small, juce::Rectangle<int> (60, 14).withPosition (juce::roundToInt (from) - 64, juce::roundToInt (y) - 7), juce::Justification::centredRight);
        drawText (g, shape() == Shape::round ? "Edge" : "End", TextStyle::small, juce::Rectangle<int> (40, 14).withPosition (juce::roundToInt (to) + 5, juce::roundToInt (y) - 7));
    }
    g.setColour (device.color());
    g.fillRect (juce::Rectangle<float> (2.0f, 8.0f).withCentre ({ xAt (value ("position") * 0.01f), y }));
}

void StrikeDisplay::draw (juce::Graphics& g)
{
    switch (shape())
    {
        case Shape::freeBar:    drawBar (g); break;
        case Shape::fixedBar:   drawTine (g); break;
        case Shape::round:      drawRound (g); break;
        case Shape::string:     drawString (g); break;
    }
    drawMallet (g);
}

//==============================================================================
/** Plays a note as it is set. The place is only set with the mallet, so that a click changes nothing. */
void StrikeDisplay::press (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || ! body().contains (e.position)) return;
    player.play (playedKey, 100);
}

void StrikeDisplay::mouseUp (const juce::MouseEvent& e)
{
    player.release();
    DeviceDisplay::mouseUp (e);
}

Hint StrikeDisplay::hintAt (juce::Point<int> p, juce::ModifierKeys keys)
{
    const auto hint = DeviceDisplay::hintAt (p, keys);
    if (hint.subject.isEmpty() && body().contains (p.toFloat())) return { toJuce (device.info (device.indexOf ("model")).choices[(std::size_t) device.choice ("model")]), { { "Click", isString() ? "Pluck it" : "Strike it" } } };
    return hint;
}
}
