#include "HitPad.h"
#include "ui/theme/Surface.h"

namespace daw::ui
{
void HitPad::refresh()
{
    DeviceDisplay::refresh();
    notes.update (device, secondsNow());
    const auto* note = notes.latest();
    const float now = note != nullptr ? std::round (24.0f * (0.35f + 0.65f * note->velocity) * juce::jmax (0.0f, 1.0f - (float) note->age / 0.35f)) / 24.0f : 0.0f;
    if (std::exchange (light, now) != now) repaint (juce::Rectangle<float> (2.0f * radius() + 4.0f, 2.0f * radius() + 4.0f).withCentre (center()).getSmallestIntegerContainer());
}

int HitPad::velocityAt (juce::Point<float> p) const
{
    const float away = p.getDistanceFrom (center()) / juce::jmax (1.0f, radius());
    return away > 1.0f ? 0 : juce::jlimit (30, 127, juce::roundToInt (127.0f - 97.0f * away));
}

void HitPad::press (const juce::MouseEvent& e)
{
    if (const int velocity = velocityAt (e.position); velocity > 0 && ! e.mods.isPopupMenu()) player.play (key, velocity);
}

void HitPad::drawGround (juce::Graphics& g)
{
    const auto c = center();
    const float r = radius();
    const auto tint = device.color();
    const auto circle = [c] (float size) { return juce::Rectangle<float> (2.0f * size, 2.0f * size).withCentre (c); };

    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillEllipse (circle (r + 2.0f).translated (0.0f, 3.0f));
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff5a5548), c.y - r, juce::Colour (0xff22211d), c.y + r));
    g.fillEllipse (circle (r));
    juce::ColourGradient skin (tint.interpolatedWith (juce::Colours::white, 0.30f), c.translated (0.0f, -0.1f * r), tint.darker (0.72f), c.translated (0.0f, 0.85f * r), true);
    skin.addColour (0.35, tint);
    g.setGradientFill (skin);
    g.fillEllipse (circle (0.90f * r));
    g.setColour (juce::Colours::white.withAlpha (0.22f));
    for (float share : { 0.68f, 0.44f }) g.drawEllipse (circle (share * r), 1.0f);
}

void HitPad::draw (juce::Graphics& g)
{
    if (light <= 0.0f) return;
    g.setColour (juce::Colours::white.withAlpha (0.55f * light));
    g.fillEllipse (juce::Rectangle<float> (1.80f * radius(), 1.80f * radius()).withCentre (center()));
}
}
