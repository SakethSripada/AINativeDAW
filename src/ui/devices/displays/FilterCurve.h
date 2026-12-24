#pragma once

#include "dsp/Processor.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/MeasuredResponse.h"
#include <memory>

namespace daw::ui
{
/** What a filter lets through, measured with a click through a copy of it. A field around the cutoff says how far the
    level of the sound and the LFO take it, and a line where it is now. The point sets cutoff and resonance, and the
    two edges of the field how far it moves. */
class FilterCurve final : public DeviceDisplay
{
public:
    explicit FilterCurve (ShownDevice&);

    void refresh() override;

    /** Where the loudest sound and the LFO take the cutoff, in hertz. */
    juce::Range<double> reach() const;

private:
    std::unique_ptr<dsp::Processor> spare;                  // set like the device, but standing still
    MeasuredResponse response;
    juce::Path line;
    float cutoffNow = 0.0f;

    FrequencyAxis axis() const                              { return { (float) getWidth() }; }
    float xOf (double hz) const                             { return axis().xOf (juce::jlimit (FrequencyAxis::lowest, FrequencyAxis::highest, hz)); }

    std::vector<Handle> handles() const override;
    void valuesChanged() override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
