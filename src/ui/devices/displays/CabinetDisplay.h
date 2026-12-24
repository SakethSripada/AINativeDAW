#pragma once

#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SoundingNotes.h"

namespace daw::ui
{
/** A rotary speaker: its open cabinet from the front, with the horn above and the drum below, and the same from above
    with the two microphones, which can be moved around the cabinet and away from it. Both rotors turn as they do in
    the device, for as long as there is something to hear or the speed has just been changed. */
class CabinetDisplay final : public DeviceDisplay
{
public:
    explicit CabinetDisplay (ShownDevice&);

    void refresh() override;
    void resized() override;

private:
    enum Meter { hornTurns, drumTurns, hornSpeed, drumSpeed, chosenSpeed, numMeters };
    std::array<float, numMeters> turning {};
    SoundingNotes notes { 4.0 };
    double movesUntil = 0.0;
    int chosen = -1;                        // the speed that was last seen

    // Where things are, worked out in resized().
    juce::Rectangle<float> cabinet, upper, lower;
    juce::Point<float> middle;
    float radius = 40.0f, reach = 30.0f;    // of the open top, and of the microphones away from it

    bool hasFront() const                   { return ! cabinet.isEmpty(); }
    juce::Rectangle<float> drum() const     { return lower.reduced (lower.getWidth() * 0.11f, lower.getHeight() * 0.12f); }
    float nearestMicrophone() const         { return radius * 1.17f + 9.0f; }
    juce::Point<float> microphone (float side) const;
    juce::Point<float> fromAbove (float turns, float far) const;

    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    void drawHorn (juce::Graphics&) const;
    void drawDrum (juce::Graphics&) const;
    void drawFromAbove (juce::Graphics&) const;
    void drawMicrophone (juce::Graphics&, float side) const;
};
}
