#pragma once

#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/KeyRow.h"
#include "ui/devices/displays/SoundingNotes.h"

namespace daw::ui
{
/** Two manuals and a pedal, which share the keys that notes have between them: the lowest octaves are the pedal's. Keys
    go down with the notes that play, and a click plays one. */
class OrganKeys final : public DeviceDisplay
{
public:
    explicit OrganKeys (ShownDevice&);

    void refresh() override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override             { player.release(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    std::optional<int> keyAt (juce::Point<float>) const;
    juce::Rectangle<float> areaOf (int key) const;

private:
    enum Row { upper, lower, pedal };
    std::array<KeyRow, 3> rows;
    juce::Rectangle<float> bench;                   // the wood that the manuals lie in
    SoundingNotes notes { 0.0 };
    std::vector<int> down;
    PlayingByMouse player { device };

    void drawGround (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    juce::Path pedalOf (int key) const;
};
}
