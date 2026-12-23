#pragma once

#include "dsp/sample/Slices.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/SampleView.h"

namespace daw::ui
{
/** The sample with its slices, each with the note that plays it. */
class SlicerWave final : public SampleView
{
public:
    using SampleView::SampleView;

    int numSlices() const                   { return (int) slices.size(); }

private:
    std::shared_ptr<const dsp::SliceSource> source;         // null until the sample has been analysed
    dsp::SliceList slices;

    void sampleChanged() override;
    void valuesChanged() override;
    void drawSample (juce::Graphics&, const SampleOutline&) override;
};

class SlicerView final : public DeviceView
{
public:
    explicit SlicerView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 980; }
    void refresh() override;
    void resized() override;

private:
    SlicerWave waveform { device };
    SampleBar bar { device, waveform };
};
}
