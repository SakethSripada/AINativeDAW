#pragma once

#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SaturatorModel.h"
#include "ui/devices/displays/TapReader.h"

namespace daw::ui
{
/** A few cycles of the wave: gray as it comes in, and glowing as the saturator makes it, white-hot where it is pressed
    flat. It lies between two red zones that begin at the ceiling and are dragged by the upper edge. While nothing plays a
    tone stands in for the sound. */
class HeatedWave final : public DeviceDisplay
{
public:
    explicit HeatedWave (ShownDevice&);

    void refresh() override;
    void resized() override;

    void setHasLabels (bool l)                              { if (std::exchange (hasLabels, l) != l) resized(); }
    /** The highest the wave gets now, before and after. */
    float peakBefore() const                                { return peakOf (before); }
    bool hasColumns() const                                 { return ! afterBars.isEmpty(); }
    float peakAfter() const                                 { return peakOf (after); }

private:
    static constexpr std::size_t shownSamples = 960, settling = 256;       // a fiftieth of a second, and what the filters need before it

    TapReader waves;
    SaturatorModel model;
    std::vector<float> heard;                               // the newest of what came in
    std::vector<float> before, after;                       // as shown
    juce::Path beforeLine, afterLine, afterBody;
    /** Noise crosses the picture hundreds of times. Lines would only cover each other then, and take long, so a dense
        wave is drawn as one bar for each column, from its lowest to its highest. */
    juce::RectangleList<float> beforeBars, afterBars;
    bool hasLabels = true, isLive = false;

    static float peakOf (const std::vector<float>&);
    float middle() const                                    { return (float) getHeight() * 0.5f; }
    float unit() const                                      { return (float) getHeight() * 0.36f; }
    bool listen();
    void showTone();
    void work (std::vector<float> input);                   // the first `settling` samples aren't shown
    void buildPaths();
    bool isDense() const;
    juce::RectangleList<float> barsOf (const std::vector<float>&) const;
    float ceiling() const                                   { return juce::Decibels::decibelsToGain (value ("ceiling")); }

    std::vector<Handle> handles() const override;
    void valuesChanged() override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};

/** What comes out for what goes in, with a dot where the sound is now. */
class SaturatorCurve final : public DeviceDisplay
{
public:
    explicit SaturatorCurve (ShownDevice& d) : DeviceDisplay (d)       { keepLayers (0.2f); }

    void refresh() override;

private:
    SaturatorModel model;
    std::array<float, SaturatorModel::points> output {};
    float level = 0.0f;                                     // of the sound now, from 0 to 1

    float side() const                                      { return (float) juce::jmin (getWidth(), getHeight()) - 12.0f; }
    juce::Point<float> placeOf (float in, float out) const;

    std::vector<Handle> handles() const override;
    void valuesChanged() override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
