#pragma once

#include "dsp/devices/harmony/HarmonyParameters.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The singers on a stage, seen from the front: left and right as they are heard, and higher up the
    louder they are. Each voice can be dragged. */
class HarmonyStage final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

private:
    juce::Point<float> placeOf (double pan, double level) const;
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class HarmonyView final : public DeviceView
{
public:
    explicit HarmonyView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override                     { return 800; }
    void refresh() override;
    void resized() override;

private:
    HarmonyStage stage { device };
};
}
