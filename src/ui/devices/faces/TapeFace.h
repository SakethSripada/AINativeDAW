#pragma once

#include "ui/devices/displays/TapeMachine.h"
#include "ui/devices/displays/TapeTone.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The machine with its reels over a row of knobs. */
class TapeFace final : public DeviceFace
{
public:
    explicit TapeFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 800, 510 }; }
    int dockedWidth() const override                    { return 480; }
    void refresh() override;

private:
    TapeMachine machine { device };
    TapeTone tone { device };

    void layOut (Page, juce::Point<int>) override;
};
}
