#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/sampled/SoundPicker.h"

namespace daw::ui
{
/** Knobs for what the sound's maker left to the player, such as its microphones. They change with the sound. */
class SoundControls final : public juce::Component
{
public:
    explicit SoundControls (ShownDevice& d) : device (d) {}

    void refresh();
    void resized() override;

private:
    ShownDevice& device;
    std::vector<std::string> names;
    std::vector<std::unique_ptr<ParameterKnob>> knobs;
};

class InstrumentView final : public DeviceView
{
public:
    explicit InstrumentView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override                     { return 654; }
    void refresh() override;
    void resized() override;

    SoundPicker& sounds()                               { return picker; }

private:
    SoundPicker picker { device };
    SoundControls controls { device };
};
}
