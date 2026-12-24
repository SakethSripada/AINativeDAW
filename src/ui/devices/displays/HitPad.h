#pragma once

#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SoundingNotes.h"

namespace daw::ui
{
/** A round pad that plays one key, harder toward its middle. It lights up with every note of the device. */
class HitPad final : public DeviceDisplay
{
public:
    HitPad (ShownDevice& d, int k) : DeviceDisplay (d), key (k)      { keepLayers (0.05f, false); }

    void refresh() override;
    void mouseUp (const juce::MouseEvent& e) override           { player.release(); DeviceDisplay::mouseUp (e); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override { return { "Pad", { { "Click", "Hit, harder toward the middle" } } }; }

    int velocityAt (juce::Point<float>) const;                  // 0 beside the pad

private:
    const int key;
    SoundingNotes notes { 0.5 };
    PlayingByMouse player { device };
    float light = 0.0f;

    float radius() const                    { return 0.5f * (float) juce::jmin (getWidth(), getHeight()) - 14.0f; }
    juce::Point<float> center() const       { return getLocalBounds().toFloat().getCentre(); }
    void press (const juce::MouseEvent&) override;
    void drawGround (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
