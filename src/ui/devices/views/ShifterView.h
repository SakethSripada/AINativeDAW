#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** The partials of a note, and where each of them lands: the left side upwards from the middle and
    the right side downwards. */
class ShiftedTones final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

private:
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

class ShifterView final : public DeviceView
{
public:
    explicit ShifterView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 660; }
    void refresh() override;
    void resized() override;

private:
    ShiftedTones tones { device };
};
}
