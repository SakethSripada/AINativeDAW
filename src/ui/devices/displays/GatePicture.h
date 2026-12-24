#pragma once

#include "dsp/devices/gate/GateParameters.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include <vector>

namespace daw::ui
{
/** What a gate or an expander lets out for a level that comes in, for a sound that gets louder. */
float gatedLevel (const ShownDevice&, float input);

/** The last seconds through a gate, in decibels: gray as the sound came in, and in color what was let out. Two lines
    say when it opens and when it shuts again, and a light at the top runs along while it is open. Until something
    plays, an example shows what the settings do. */
class GateHistory final : public DeviceDisplay
{
public:
    explicit GateHistory (ShownDevice& d) : DeviceDisplay (d)           { keepLayers (0.10f); }

    void refresh() override;
    void resized() override;

    void setHasLabels (bool l)                              { if (std::exchange (hasLabels, l) != l) resized(); }
    /** The share of the picture in which sound was let out. */
    float shareOpen() const;
    /** The reduction, which falls slowly enough to be read. */
    float reduction() const                                 { return held; }

private:
    struct Point { float input = quietest, output = quietest; };
    static constexpr float quietest = -80.0f, step = 2.0f;
    static constexpr double columnTime = 1.0 / 60.0;

    std::vector<Point> points;                              // a ring with the oldest at `next`
    std::size_t next = 0;
    Point column;                                           // the one that is being filled
    double lastTime = 0.0, sinceColumn = 0.0;
    float held = 0.0f;
    bool hasLabels = true, hasPlayed = false;

    static constexpr float top = 10.0f;
    float bottom() const                                    { return (float) getHeight() - (hasLabels ? 18.0f : 4.0f); }
    float yOf (float db) const                              { return top + juce::jlimit (0.0f, 1.0f, db / quietest) * (bottom() - top); }
    static bool isOpen (const Point& p)                     { return p.output > quietest && p.output > p.input - 3.0f; }
    void makeExample();

    std::vector<Handle> handles() const override;
    void valuesChanged() override                           { if (! hasPlayed) makeExample(); }
    void drawGround (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};

/** The same as a curve: what goes out for what goes in, with a dot where the sound is now. */
class GateCurve final : public DeviceDisplay
{
public:
    explicit GateCurve (ShownDevice& d) : DeviceDisplay (d)             { keepLayers (0.10f); }

    void refresh() override;

private:
    static constexpr float quietest = -80.0f;
    float shownInput = quietest;

    float xOf (float db) const                              { return (1.0f - db / quietest) * (float) getWidth(); }
    float yOf (float db) const                              { return juce::jlimit (0.0f, (float) getHeight(), db / quietest * (float) getHeight()); }

    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
