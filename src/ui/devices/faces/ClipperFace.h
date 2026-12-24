#pragma once

#include "ui/devices/displays/ClipperPicture.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The waves with what is cut off them, and the curve that does it. */
class ClipperFace final : public DeviceFace
{
public:
    explicit ClipperFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 780, 480 }; }
    int dockedWidth() const override                    { return 480; }
    void refresh() override;

private:
    ClipperWaves waves { device };
    ClipperCurve curve { device };

    void layOut (Page, juce::Point<int>) override;
};
}
