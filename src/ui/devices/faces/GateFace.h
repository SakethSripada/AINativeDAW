#pragma once

#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/GatePicture.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** What is let through and what is kept out, over time and as a curve. */
class GateFace final : public DeviceFace
{
public:
    explicit GateFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 780, 480 }; }
    int dockedWidth() const override                    { return 500; }
    void refresh() override;

private:
    GateHistory history { device };
    GateCurve curve { device };
    SidechainChoice sidechain { device };
    int arranged = -1;                                  // the mode that the controls stand for

    void layOut (Page, juce::Point<int> size) override;
};
}
