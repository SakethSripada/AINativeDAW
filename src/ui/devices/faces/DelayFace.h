#pragma once

#include "ui/devices/displays/EchoHops.h"
#include "ui/devices/faces/DeviceFace.h"
#include "ui/devices/faces/TimeBox.h"

namespace daw::ui
{
/** Echoes that bounce along the beats of the song, and the two times that they bounce in. */
class DelayFace final : public DeviceFace
{
public:
    explicit DelayFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 760, 480 }; }
    int dockedWidth() const override                    { return 480; }
    void refresh() override;

private:
    EchoHops hops { device };
    TimeBox leftNote { device, "leftNote", "Left" }, rightNote { device, "rightNote", "Right" }, leftTime { device, "leftTime", "Left" }, rightTime { device, "rightTime", "Right" };
    ParameterSegments modes { device, "mode", {} };     // a menu on the full page
    bool wasSynced = true;

    void layOut (Page, juce::Point<int> size) override;
};
}
