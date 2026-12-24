#pragma once

#include "ui/devices/displays/CabinetDisplay.h"
#include "ui/devices/faces/DeviceFace.h"
#include "ui/devices/faces/SpeedLever.h"

namespace daw::ui
{
class RotaryFace final : public DeviceFace
{
public:
    explicit RotaryFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 780, 500 }; }
    int dockedWidth() const override                    { return 640; }
    void refresh() override;

private:
    CabinetDisplay cabinet { device };
    SpeedLever lever { device };

    void layOut (Page, juce::Point<int>) override;
};
}
