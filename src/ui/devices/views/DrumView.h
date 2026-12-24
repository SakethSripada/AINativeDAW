#pragma once

#include "dsp/devices/drum/DrumDevice.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SampleOutline.h"

namespace daw::ui
{
/** The sound of one full hit, played by a spare copy of the drum. */
class DrumHit : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

protected:
    /** Gives the copy all settings of the drum that is shown, and says which one is its length. */
    virtual void copySettings (dsp::DrumDevice&) const;
    virtual std::string lengthId() const        { return "length"; }

private:
    dsp::DrumDevice spare;
    SampleOutline waveform;
    double end = 0.0, span = 0.25;          // seconds: where the hit has died away, and across the drawing

    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class DrumView final : public DeviceView
{
public:
    explicit DrumView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 520; }
    void refresh() override;
    void resized() override;

private:
    DrumHit hit { device };
};
}
