#pragma once

#include "dsp/devices/vocoder/VocoderDevice.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The bands from low to high, each as high as the voice is loud there. The ends can be dragged. With the
    other engine, which has no bands, a mouth opens with the voice. */
class VocoderBands final : public DeviceDisplay
{
public:
    explicit VocoderBands (ShownDevice& d) : DeviceDisplay (d)  { keepLayers (0.12f); }

    void refresh() override;

private:
    std::array<float, dsp::vocoder::mostBands> levels {};   // 0 to 1
    float loudness = 0.0f;                                  // of the voice, for the mouth

    juce::Rectangle<float> bandArea (int band) const;       // up to the loudest

    bool usesBands() const                                  { return device.choice ("engine") == dsp::vocoder::bandEngine; }
    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    void drawMouth (juce::Graphics&) const;
};
}
