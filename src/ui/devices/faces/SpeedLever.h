#pragma once

#include "ui/devices/displays/SoundingNotes.h"
#include "ui/devices/ParameterControls.h"
#include "ui/support/Motion.h"

namespace daw::ui
{
/** The switch of a rotary speaker: a lever with stop in the middle, slow to the left and fast to the right. Below it
    is how fast horn and drum turn at this moment, on their way to the speed that was chosen. */
class SpeedLever final : public ParameterControl, public HintSource
{
public:
    explicit SpeedLever (ShownDevice&);

    void refresh() override;
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override     { repaint(); }
    void focusLost (FocusChangeType) override       { repaint(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    /** The middle of the word for a choice, as in the device's table. */
    juce::Point<int> placeOf (int choice) const;

private:
    motion::Glide angle;                            // -1 is slow and 1 fast
    motion::Steps steps;
    int shown = 0;
    std::optional<int> held;                        // where the mouse has it, until it is let go
    std::array<int, 2> shownSpeeds {};              // in tenths, as written

    juce::Point<float> pivot() const                { return { (float) getWidth() * 0.5f, (float) getHeight() - 38.0f }; }
    float reach() const                             { return juce::jmin ((float) getWidth() * 0.34f, (float) getHeight() - 74.0f); }
    juce::Point<float> at (float place, float far) const;
    int nearestTo (juce::Point<float>) const;
    void choose (int);
};
}
