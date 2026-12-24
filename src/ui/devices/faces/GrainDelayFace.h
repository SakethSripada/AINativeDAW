#pragma once

#include "ui/devices/displays/GrainStream.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The grains in a wide window over what makes them. */
class GrainDelayFace final : public DeviceFace
{
public:
    explicit GrainDelayFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 800, 500 }; }
    int dockedWidth() const override                    { return 560; }
    void refresh() override;

private:
    GrainStream stream { device };
    bool wasSynced = false;                             // when it was laid out

    void layOut (Page, juce::Point<int>) override;
};
}
