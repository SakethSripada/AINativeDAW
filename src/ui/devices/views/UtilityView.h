#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** Where the sound sits between the speakers. */
class StereoField final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

private:
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class UtilityView final : public DeviceView
{
public:
    explicit UtilityView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 420; }
    void refresh() override;
    void resized() override;

private:
    StereoField field { device };
};
}
