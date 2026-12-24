#pragma once

#include "dsp/devices/vocoder/VocoderDevice.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The bands from low to high, each as high as the voice is loud there. The ends can be dragged. */
class VocoderBands final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

    void refresh() override;

private:
    std::array<float, dsp::vocoder::mostBands> levels {};   // 0 to 1

    bool usesBands() const                                  { return device.choice ("engine") == dsp::vocoder::bandEngine; }
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class VocoderView final : public DeviceView
{
public:
    explicit VocoderView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override                         { return 780; }
    void refresh() override;
    void resized() override;

private:
    VocoderBands bands { device };
    SidechainChoice sidechain { device };
};
}
