#include "SpeedLever.h"
#include "dsp/devices/rotary/RotaryParameters.h"
#include "ui/theme/DeviceSurface.h"
#include "ui/theme/Text.h"
#include <algorithm>

namespace daw::ui
{
namespace
{
using dsp::rotary::Speed;
constexpr std::array order { Speed::slow, Speed::brake, Speed::fast };     // from left to right
constexpr std::array words { "Slow", "Stop", "Fast" };
constexpr std::size_t firstSpeed = 2;                                       // among the device's meters

float placeFor (int choice)     { return (float) (std::ranges::find (order, (Speed) choice) - order.begin()) - 1.0f; }
}

SpeedLever::SpeedLever (ShownDevice& d) : ParameterControl (d, "speed", "Speed")
{
    setTitle ("Speed");
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    shown = juce::roundToInt (value());
    angle.jump ((double) placeFor (shown));
}

juce::Point<float> SpeedLever::at (float place, float far) const      { return pivot().getPointOnCircumference (far, place * 0.95f); }
juce::Point<int> SpeedLever::placeOf (int choice) const               { return at (placeFor (choice), reach() + 18.0f).roundToInt(); }

void SpeedLever::refresh()
{
    if (const int now = held.value_or (juce::roundToInt (value())); std::exchange (shown, now) != now)
    {
        angle.to ((double) placeFor (now), motion::time::release);
        steps.rest();
        repaint();
    }

    if (angle.isMoving())
    {
        angle.step (steps.next (secondsNow()), 0.004);
        repaint();
    }

    const std::array now { juce::roundToInt (device.meter (firstSpeed) * 10.0f), juce::roundToInt (device.meter (firstSpeed + 1) * 10.0f) };
    if (std::exchange (shownSpeeds, now) != now) repaint (getLocalBounds().removeFromBottom (32));
}

void SpeedLever::paint (juce::Graphics& g)
{
    const auto center = pivot();
    const float far = reach(), place = (float) angle.value();
    const auto accent = device.color();

    juce::Path slot;
    slot.addCentredArc (center.x, center.y, far * 0.72f, far * 0.72f, 0.0f, -0.95f, 0.95f, true);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.strokePath (slot, juce::PathStrokeType (11.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (juce::Colours::white.withAlpha (0.07f));
    g.strokePath (slot, juce::PathStrokeType (1.0f));

    for (std::size_t i = 0; i < order.size(); ++i)
    {
        const bool isChosen = (int) order[i] == shown;
        const auto word = juce::Rectangle<int> (44, 16).withCentre (placeOf ((int) order[i]));
        g.setColour (isChosen ? accent.interpolatedWith (juce::Colours::white, 0.25f) : color::text2);
        drawText (g, words[i], isChosen ? TextStyle::strong : TextStyle::body, word, juce::Justification::centred);
        drawDot (g, at (placeFor ((int) order[i]), far + 2.0f), 4.0f, isChosen ? accent : color::outlineHover);
    }

    // The lever with its shade, and a knob of the color of the device.
    const auto tip = at (place, far * 0.72f);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawLine ({ center.translated (1.0f, 3.0f), tip.translated (1.0f, 3.0f) }, 6.0f);
    g.setColour (juce::Colour (0xff8f959b));
    g.drawLine ({ center, tip }, 5.0f);
    g.setColour (juce::Colours::white.withAlpha (0.35f));
    g.drawLine ({ center.translated (-1.0f, 0.0f), tip.translated (-1.0f, 0.0f) }, 1.0f);

    drawDot (g, tip.translated (0.0f, 2.0f), 22.0f, juce::Colours::black.withAlpha (0.40f));
    const auto knob = juce::Rectangle<float> (20.0f, 20.0f).withCentre (tip);
    g.setGradientFill (juce::ColourGradient::vertical (accent.interpolatedWith (juce::Colours::white, 0.30f), knob.getY(), accent.darker (0.45f), knob.getBottom()));
    g.fillEllipse (knob);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff6a7076), center.y - 9.0f, juce::Colour (0xff2b2e31), center.y + 9.0f));
    g.fillEllipse (juce::Rectangle<float> (18.0f, 18.0f).withCentre (center));

    auto numbers = getLocalBounds().removeFromBottom (18);
    for (int i : { 0, 1 })
    {
        const auto half = i == 0 ? numbers.removeFromLeft (getWidth() / 2) : numbers;
        g.setColour (color::text2);
        drawText (g, (i == 0 ? "Horn " : "Drum ") + juce::String ((float) shownSpeeds[(std::size_t) i] * 0.1f, 1) + " Hz", TextStyle::small, half, juce::Justification::centred);
    }
    drawFocusRing (g, *this, getLocalBounds().toFloat());
}

int SpeedLever::nearestTo (juce::Point<float> p) const
{
    const auto nearest = std::ranges::min_element (order, {}, [&] (Speed s) { return p.getDistanceFrom (at (placeFor ((int) s), reach() * 0.85f)); });
    return (int) *nearest;
}

void SpeedLever::choose (int choice)
{
    if (choice != juce::roundToInt (value())) device.set (id, choice);
}

void SpeedLever::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return showMenu ({});
    held = nearestTo (e.position);
    refresh();
}

void SpeedLever::mouseDrag (const juce::MouseEvent& e)
{
    if (! held) return;
    held = nearestTo (e.position);
    refresh();
}

/** Only now, so that a pull past the middle doesn't stop the speaker on its way. */
void SpeedLever::mouseUp (const juce::MouseEvent&)
{
    if (const auto choice = std::exchange (held, std::nullopt)) choose (*choice);
}

bool SpeedLever::keyPressed (const juce::KeyPress& key)
{
    const int way = key == juce::KeyPress::rightKey ? 1 : key == juce::KeyPress::leftKey ? -1 : 0;
    if (way == 0) return false;
    const int now = juce::roundToInt (placeFor (juce::roundToInt (value()))) + 1;
    choose ((int) order[(std::size_t) juce::jlimit (0, 2, now + way)]);
    return true;
}

Hint SpeedLever::hintAt (juce::Point<int>, juce::ModifierKeys)     { return { "Speed", { { "Click or drag", "Slow, stop or fast" } } }; }
}
