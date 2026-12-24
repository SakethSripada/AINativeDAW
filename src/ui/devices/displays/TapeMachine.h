#pragma once

#include "dsp/devices/tape/TapeParameters.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/Ring.h"
#include "ui/devices/displays/TapReader.h"

namespace daw::ui
{
/** The machine: reels, a cassette or a record that turn as fast as real ones do while the song plays, and slow down
    and hurry with the wavering of the pitch. Below runs the pitch of the last seconds, with a point for how much
    it wavers and trembles. On the right is the level on the tape, with a marker for the drive. */
class TapeMachine final : public DeviceDisplay
{
public:
    explicit TapeMachine (ShownDevice&);

    void refresh() override;
    void resized() override;
    void setHasLabels (bool l)                              { if (std::exchange (hasLabels, l) != l) resized(); }

    /** Turns a second of what is on the left and on the right, or of a record. */
    static std::array<double, 2> turnsPerSecond (dsp::tape::Medium, int speed);
    double turned() const                                   { return angles[0]; }       // of the left one, in turns

private:
    static constexpr float seconds = 4.0f, mostCents = 30.0f, highest = 12.0f, lowest = -36.0f, usualLevel = -12.0f;

    struct Column { float cents = 0.0f, contact = 1.0f; };

    TapReader motion;
    std::vector<Column> columns;                            // a ring with the oldest at `next`
    std::size_t next = 0;
    Column current;
    int numInColumn = 0;
    float cents = 0.0f, level = lowest;
    double lastTime = 0.0, pace = 0.0;                      // of the motor: 1 at its speed
    std::array<double, 2> angles { 0.1, 0.27 };
    bool hasLabels = true;

    dsp::tape::Medium medium() const                        { return (dsp::tape::Medium) device.choice ("medium"); }
    juce::Rectangle<int> meterArea() const                  { return getLocalBounds().removeFromRight (hasLabels ? 64 : 40); }
    juce::Rectangle<int> stripArea() const                  { return getLocalBounds().withTrimmedRight (meterArea().getWidth()).removeFromBottom (hasLabels ? 62 : 40); }
    juce::Rectangle<int> machineArea() const                { return getLocalBounds().withTrimmedRight (meterArea().getWidth()).withTrimmedBottom (stripArea().getHeight()); }
    float yOf (float db) const;

    bool readMotion();
    void turn();

    /** What turns: its middles and radius, and how much tape is on each. */
    struct Turning { std::array<juce::Point<float>, 2> centers; float radius = 0.0f; };
    Turning turning() const;

    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    void drawReels (juce::Graphics&) const;
    void drawCassette (juce::Graphics&) const;
    void drawRecord (juce::Graphics&) const;
    void drawTurning (juce::Graphics&) const;
    void drawStrip (juce::Graphics&) const;
    void drawLevel (juce::Graphics&) const;
};
}
