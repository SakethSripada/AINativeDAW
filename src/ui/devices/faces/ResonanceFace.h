#pragma once

#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/ResonancePicture.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** A wide spectrum with what is taken out of it. */
class ResonanceFace final : public DeviceFace
{
public:
    explicit ResonanceFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 820, 510 }; }
    int dockedWidth() const override                    { return 500; }
    void refresh() override;

private:
    ResonancePicture picture { device };
    SidechainChoice sidechain { device };

    void layOut (Page, juce::Point<int>) override;
};
}
