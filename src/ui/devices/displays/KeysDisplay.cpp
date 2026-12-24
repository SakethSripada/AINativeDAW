#include "KeysDisplay.h"
#include "model/MusicalKey.h"

namespace daw::ui
{
KeysDisplay::KeysDisplay (ShownDevice& d, int first, int last) : DeviceDisplay (d)
{
    keepLayers (0.0f, false);
    keys.first = first;
    keys.last = last;
}

void KeysDisplay::setRange (int from, int to)
{
    if (from == lowest && to == highest) return;
    lowest = from;
    highest = to;
    resized();
    repaint();
}

void KeysDisplay::setRoot (int key)         { if (std::exchange (root, key) != key) repaint(); }

void KeysDisplay::resized()
{
    DeviceDisplay::resized();
    keys.area = getLocalBounds().toFloat().reduced (4.0f, 3.0f);
}

void KeysDisplay::refresh()
{
    DeviceDisplay::refresh();
    notes.update (device, secondsNow());

    std::vector<int> now;
    for (auto& n : notes.all()) if (n.isHeld && keys.contains (n.key)) now.push_back (n.key);
    std::ranges::sort (now);
    if (now == down) return;
    for (auto* list : { &down, &now }) for (int key : *list) repaint (keys.areaOf (key).expanded (2.0f).getSmallestIntegerContainer());
    down = std::move (now);
}

void KeysDisplay::drawGround (juce::Graphics& g)
{
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRect (keys.area.expanded (1.0f));
    keys.draw (g);

    g.setColour (juce::Colours::black.withAlpha (0.55f));
    for (int key = keys.first; key <= keys.last; ++key)
        if (! KeyRow::isBlack (key) && (key < lowest || key > highest)) g.fillRect (keys.areaOf (key));
}

void KeysDisplay::draw (juce::Graphics& g)
{
    for (int key : down) keys.drawPressed (g, key, device.color());
    if (! keys.contains (root)) return;
    const auto r = keys.areaOf (root);
    g.setColour (device.color().darker (0.25f));
    g.fillEllipse (juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ r.getCentreX(), r.getBottom() - (KeyRow::isBlack (root) ? 7.0f : 18.0f) }));
}

int KeysDisplay::velocityAt (int key, float y) const
{
    const auto r = keys.areaOf (key);
    return juce::jlimit (40, 127, juce::roundToInt (40.0f + 87.0f * (y - r.getY()) / r.getHeight()));
}

void KeysDisplay::mouseDown (const juce::MouseEvent& e)
{
    if (const auto key = keys.keyAt (e.position); key && ! e.mods.isPopupMenu()) player.play (*key, velocityAt (*key, e.position.y));
}

void KeysDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (const auto key = keys.keyAt (e.position); key && player.key()) player.play (*key, velocityAt (*key, e.position.y));
}

Hint KeysDisplay::hintAt (juce::Point<int> p, juce::ModifierKeys)
{
    if (const auto key = keys.keyAt (p.toFloat())) return { pitchName (*key), { { "Click", "Play, harder toward the front" } } };
    return {};
}
}
