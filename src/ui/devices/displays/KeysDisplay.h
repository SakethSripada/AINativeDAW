#pragma once

#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/KeyRow.h"
#include "ui/devices/displays/SoundingNotes.h"

namespace daw::ui
{
/** Piano keys under an instrument. Those of the notes that sound are lit, and a click plays one, harder toward its front. */
class KeysDisplay final : public DeviceDisplay
{
public:
    /** Both ends are white keys. */
    KeysDisplay (ShownDevice&, int first, int last);

    /** Keys that the instrument has a sound for; the others are darker. */
    void setRange (int from, int to);
    /** A key with a dot, or -1. */
    void setRoot (int key);

    void refresh() override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override             { player.release(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    juce::Rectangle<float> areaOf (int key) const               { return keys.areaOf (key); }

private:
    KeyRow keys;
    int lowest = 0, highest = 127, root = -1;
    SoundingNotes notes { 0.0 };
    std::vector<int> down;
    PlayingByMouse player { device };

    int velocityAt (int key, float y) const;
    void drawGround (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
