#pragma once

#include "ui/devices/displays/DrumHit.h"
#include "ui/devices/displays/HitPad.h"
#include "ui/devices/faces/ChoiceGrid.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
class DrumFace final : public DeviceFace
{
public:
    explicit DrumFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 880, 512 }; }
    int dockedWidth() const override                    { return 480; }
    void refresh() override;

private:
    ChoiceGrid models;
    DrumHit hit { device };
    HitPad pad { device, 60 };

    void layOut (Page, juce::Point<int>) override;
};
}
