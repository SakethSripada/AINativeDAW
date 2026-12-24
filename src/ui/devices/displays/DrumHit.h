#pragma once

#include "dsp/devices/drum/DrumDevice.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** What one full hit of a drum is made of, played by a spare copy of it: the snap at its start, the body and the noise,
    on one line of time. While the knob of one of them is turned, the others step back. */
class DrumHit : public DeviceDisplay
{
public:
    /** `prefix` stands before the names of the drum's settings, as in a kit. */
    explicit DrumHit (ShownDevice&, std::string prefix = {});

    void refresh() override;

    enum Layer { noise, body, snap, numLayers };        // from the back to the front
    /** From 0 to 1, how loud a layer is at its loudest, compared with the whole hit. */
    float peakOf (Layer) const;

protected:
    /** Gives the copy all settings of the drum that is shown. */
    virtual void copySettings (dsp::DrumDevice&) const;

private:
    const std::string prefix;
    dsp::DrumDevice spare;
    std::array<std::vector<float>, (std::size_t) numLayers> levels;     // for each pixel
    std::array<float, (std::size_t) numLayers> settings {};             // of the three knobs, to see which one is turned
    std::optional<Layer> turned;
    double end = 0.0, span = 0.25;                      // seconds: where the hit has died away, and across the drawing

    static const char* nameOf (Layer);
    juce::Colour colorOf (Layer) const;
    std::vector<float> play (std::initializer_list<Layer> silent, int longest);
    void drawLayer (juce::Graphics&, Layer, juce::Rectangle<float> area) const;

    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override {}
};
}
