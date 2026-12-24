#pragma once

#include "ui/devices/displays/KitPads.h"
#include "ui/devices/faces/DeviceFace.h"
#include "ui/devices/faces/KitPages.h"

namespace daw::ui
{
class KitFace final : public DeviceFace
{
public:
    explicit KitFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 860, 570 }; }
    int dockedWidth() const override                    { return 800; }
    void refresh() override;

    KitPads& pads()                                     { return keys; }

private:
    KitPads keys { device };
    std::array<std::unique_ptr<PadPage>, dsp::kit::numPads> pages;      // each made when it is first shown
    std::unique_ptr<DrumTable> table;                                   // and so is this

    PadPage& page (int pad);
    void layOut (Page, juce::Point<int>) override;
};
}
