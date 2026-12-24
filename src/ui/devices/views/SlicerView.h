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
    bool isReady() const                    { return source != nullptr; }

    void refresh() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    std::shared_ptr<const dsp::SliceSource> source;         // null until the sample has been analyzed
    dsp::SliceList slices;
    std::string editText;
    dsp::SliceEdits edits;

    /** A cut on its way to another place. */
    struct Moving { double from = 0, to = 0; };
    std::optional<Moving> moving;

    double secondsAt (float x) const;
    float xOfSeconds (double) const;
    std::optional<double> cutAt (float x) const;
    std::optional<std::pair<double, double>> sliceAt (float x) const;
    void findAgain();
    void store (const dsp::SliceEdits&);
    void showMenu (float x);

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
