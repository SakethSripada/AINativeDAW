#pragma once

#include "dsp/control/Lfo.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/MeasuredResponse.h"

namespace daw::ui
{
/** The table of an oscillator as a stack of waves, and the one that plays, warped as it is heard. */
class TableDisplay final : public DeviceDisplay
{
public:
    TableDisplay (ShownDevice& d, int oscillator) : DeviceDisplay (d), prefix ("osc" + std::to_string (oscillator) + ".") {}

private:
    static constexpr int points = 128;
    static constexpr int stacked = 12;

    const std::string prefix;
    std::array<float, points> wave {};

    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

/** What one of the synth's filters lets through. */
class SynthFilterCurve final : public DeviceDisplay
{
public:
    SynthFilterCurve (ShownDevice& d, int filter) : DeviceDisplay (d), prefix ("filter" + std::to_string (filter) + ".") {}

private:
    const std::string prefix;
    MeasuredResponse response;
    juce::Path line;

    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

/** One cycle of an LFO with a fixed shape. */
class LfoDisplay final : public DeviceDisplay
{
public:
    LfoDisplay (ShownDevice& d, int lfo) : DeviceDisplay (d), prefix ("lfo" + std::to_string (lfo) + ".") {}

    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override     { return { "LFO", { { "Shape: Curve", "Draw your own" } } }; }

private:
    const std::string prefix;

    void draw (juce::Graphics&) override;
};
}
