#pragma once

#include "ui/devices/displays/DeesserCurve.h"
#include "ui/devices/displays/WaveHistory.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The highs of a voice with what is taken out of them, over the last seconds of the voice. */
class DeesserFace final : public DeviceFace
{
public:
    explicit DeesserFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 780, 480 }; }
    int dockedWidth() const override                    { return 480; }

private:
    DeesserCurve curve { device };
    WaveHistory waves { device, { "Turned down", 24.0f, false, 0 } };

    void layOut (Page, juce::Point<int>) override;
};
}
