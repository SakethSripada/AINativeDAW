#pragma once

#include "dsp/control/Lfo.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/MeasuredResponse.h"
#include "ui/devices/wavetable/ModulatedValue.h"

namespace daw::ui
{
/** What one of the synth's filters lets through, and thin how far modulation takes it. */
class SynthFilterCurve final : public DeviceDisplay
{
public:
    /** With `motion`, a thin line goes where notes take the filter. */
    SynthFilterCurve (ShownDevice& d, int filter, ModulatedValue* m = nullptr)
        : DeviceDisplay (d), prefix ("filter" + std::to_string (filter) + "."), motion (m) { keepLayers(); }

    void refresh() override;

private:
    const std::string prefix;
    ModulatedValue* const motion;
    SoundingNotes notes { 4.0 };
    MeasuredResponse response;
    MeasuredResponseOf<2048> movedResponse;
    juce::Path line, moved;                 // the second while notes sound
    float movedCutoff = 0.0f;

    template <class Response> juce::Path lineFor (Response&, float cutoff) const;
    float top() const                       { return hasTitle() ? (float) titleHeight : 0.0f; }
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;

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
