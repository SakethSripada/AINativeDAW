#pragma once

#include "dsp/Processor.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** A low tone before and after, with the rate to the right and the bits upwards on one point. */
class CrushedWave final : public DeviceDisplay
{
public:
    explicit CrushedWave (ShownDevice&);

private:
    static constexpr int length = 1024;

    std::unique_ptr<dsp::Processor> spare;
    std::array<float, length> before {}, after {};

    std::vector<Handle> handles() const override;
    void valuesChanged() override;
    void draw (juce::Graphics&) override;
};

class CrushView final : public DeviceView
{
public:
    explicit CrushView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 590; }
    void refresh() override;
    void resized() override;

private:
    CrushedWave wave { device };
};
}
