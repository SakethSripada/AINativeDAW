#pragma once

#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** What comes out of the compressor for a steady level, before makeup. */
float compressedLevel (const ShownDevice&, float input);

/** What a compressor's settings do, for whoever draws it without its audio. */
struct CompressorBehavior
{
    float (*outputFor) (const ShownDevice&, float input);           // for a steady level, before makeup, in dB
    float (*attack) (const ShownDevice&), (*release) (const ShownDevice&);      // milliseconds
};

/** The last seconds of a compressor in one picture: the level before in gray, after it in its color, and hanging
    from the top how much is turned down. The threshold is a line to drag. Until something has played it shows
    what the settings would do to a drum loop. */
class CompressorHistory final : public DeviceDisplay
{
public:
    /** Without a behavior it is that of the plain compressor. The device publishes its reduction, input and output first. */
    explicit CompressorHistory (ShownDevice&, CompressorBehavior = usual());

    void refresh() override;
    void resized() override;

    /** In the chain there is no room for words. */
    void setHasLabels (bool l)                          { if (std::exchange (hasLabels, l) != l) resized(); }
    bool isExample() const                              { return ! hasPlayed; }

private:
    static CompressorBehavior usual();
    const CompressorBehavior behavior;

    struct Point { float before = quietest, after = quietest, reduction = 0.0f; };
    static constexpr float quietest = -60.0f, loudest = 3.0f, step = 2.0f;

    std::vector<Point> points;                          // a ring with the oldest at `next`
    std::size_t next = 0;
    bool hasPlayed = false, hasLabels = true;

    float yOf (float db) const                          { return (loudest - db) / (loudest - quietest) * floor(); }
    float floor() const                                 { return (float) getHeight() - (hasLabels ? 18.0f : 6.0f); }
    void makeExample();

    void valuesChanged() override                       { if (! hasPlayed) makeExample(); }
    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
