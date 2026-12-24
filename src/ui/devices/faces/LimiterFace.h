#pragma once

#include "ui/devices/displays/LimiterPicture.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** Peaks against a ceiling, and how loud the result is. */
class LimiterFace final : public DeviceFace
{
public:
    explicit LimiterFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 780, 480 }; }
    int dockedWidth() const override                    { return 480; }
    void refresh() override;

private:
    LimiterPicture picture { device };
    LoudnessPanel loudness { device };

    void layOut (Page, juce::Point<int>) override;
};
}
