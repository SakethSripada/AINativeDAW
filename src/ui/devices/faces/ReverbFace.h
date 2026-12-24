#pragma once

#include "ui/devices/displays/ReverbSpace.h"
#include "ui/devices/displays/ReverbTail.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** A look into the space, and what makes it: its kind, its size, how long it rings and what rises from it. */
class ReverbFace final : public DeviceFace
{
public:
    explicit ReverbFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 760, 480 }; }
    int dockedWidth() const override                    { return 440; }
    void refresh() override;

private:
    ReverbSpace space { device };
    ReverbTail tail { device };
    ParameterKnob duck { device, "duck", "Duck", Knob::Size::large };       // a slider on the full page
    ParameterSegments modes { device, "mode", {} };     // where the pictures of the tiles have no room

    void layOut (Page, juce::Point<int> size) override;
};
}
