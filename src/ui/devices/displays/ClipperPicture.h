#pragma once

#include "ui/devices/displays/WaveHistory.h"

namespace daw::ui
{
/** The waves of a clipper, with what it cuts off lit up, and its ceiling to drag. */
class ClipperWaves final : public WaveHistory
{
public:
    explicit ClipperWaves (ShownDevice& d) : WaveHistory (d, { "Cut off", 24.0f, false, {}, color::reduction }) {}

private:
    bool isMatched() const                  { return device.isOn ("levelMatch"); }
    float outputGain() const                { return juce::Decibels::decibelsToGain (value ("output")); }
    float inputGain() const override        { return outputGain() * (isMatched() ? 1.0f : juce::Decibels::decibelsToGain (value ("input"))); }
    float ceilingHeight() const;            // from the middle, as it comes out

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

/** What the clipper makes of a wave that rises from silence to above full scale, with points for the input and for
    how round the corner is. */
class ClipperCurve final : public DeviceDisplay
{
public:
    explicit ClipperCurve (ShownDevice&);

private:
    static constexpr int numPoints = 160;
    static constexpr float most = 1.5f;     // of the scale, times full scale

    std::unique_ptr<dsp::Processor> spare;
    std::array<float, numPoints> output {};

    float yOf (float level) const           { return (float) getHeight() - 8.0f - level / most * ((float) getHeight() - 16.0f); }
    float xOf (float level) const           { return level / most * (float) getWidth(); }

    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override    {}
};
}
