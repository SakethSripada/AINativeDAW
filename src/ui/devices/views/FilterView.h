#pragma once

#include "dsp/Processor.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/MeasuredResponse.h"

namespace daw::ui
{
class FilterCurve final : public DeviceDisplay
{
public:
    explicit FilterCurve (ShownDevice&);

    void refresh() override;

private:
    std::unique_ptr<dsp::Processor> spare;              // set like the device, but standing still
    MeasuredResponse response;
    juce::Path line;
    float cutoffNow = 0.0f;

    std::vector<Handle> handles() const override;
    void valuesChanged() override;
    void draw (juce::Graphics&) override;
};

class FilterView final : public DeviceView
{
public:
    explicit FilterView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 780; }
    void refresh() override;
    void resized() override;

private:
    FilterCurve curve { device };
    SidechainChoice sidechain { device };
};
}
