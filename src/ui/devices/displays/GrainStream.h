#pragma once

#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/TapReader.h"

namespace daw::ui
{
/** The grains as they are played: how far back each was cut out, its pitch, its length and its direction. Behind them
    the sound that they are cut from runs from left, where it is new, to right. Frozen, it stands still. One point
    moves the delay and the pitch, another how far the grains stray from there. */
class GrainStream final : public DeviceDisplay
{
public:
    explicit GrainStream (ShownDevice&);

    void refresh() override;
    void setHasLabels (bool l)                              { if (std::exchange (hasLabels, l) != l) resized(); }
    int numGrains() const                                   { return (int) grains.size(); }
    /** How far the sound behind the grains has run, in seconds. */
    double recorded() const                                 { return clock; }

private:
    static constexpr double afterglow = 0.6;                // seconds that a grain can still be seen after its end

    struct Grain { double born; float back, semitones, seconds, side, strength; bool isReversed; };
    struct Heard { double at = -100.0; float level = 0.0f; };

    TapReader started;
    std::vector<Grain> grains;
    std::array<Heard, 720> heard;                           // of the recording, a ring with the newest before `next`
    std::size_t next = 0;
    double span = 2.0, mostSemitones = 28.0;                // seconds across the drawing, and up and down
    double tempo = 120.0, lastTime = 0.0, now = 0.0, clock = 0.0;
    bool hasLabels = true;

    bool isSynced() const                                   { return device.isOn ("sync"); }
    double delay() const;                                   // seconds
    float bottom() const                                    { return (float) getHeight() - (hasLabels ? 16.0f : 0.0f); }
    float xOf (double seconds) const;
    double secondsAt (float x) const;
    float yOf (double semitones) const;
    double semitonesAt (float y) const                      { return (1.0 - 2.0 * (double) y / bottom()) * mostSemitones; }

    bool readGrains();
    bool record (double step);
    bool fitRuler();
    float halfHeight (float side) const;                    // of a grain: lower the farther it is to a side
    void drawGrain (juce::Graphics&, juce::Rectangle<float>, bool isReversed, float strength, bool isLit) const;
    void drawExample (juce::Graphics&) const;
    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
