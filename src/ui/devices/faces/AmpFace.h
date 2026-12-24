#pragma once

#include "ui/controls/Button.h"
#include "ui/devices/displays/AmpRig.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** An amplifier as one stands before it: the cabinet with its microphone and the glowing tubes, and below them the
    front panel with a lamp. */
class AmpFace final : public DeviceFace
{
public:
    explicit AmpFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 860, 540 }; }
    int dockedWidth() const override                    { return 560; }
    void refresh() override;
    void paint (juce::Graphics&) override;

private:
    AmpRig rig { device };
    AmpTubes tubes { device };
    AmpTone tone { device };
    Button file { "A cabinet file of your own: open or remove", Icon::folder };
    juce::Rectangle<int> panel;                         // the front panel, empty where there is none

    void layOut (Page, juce::Point<int>) override;
};
}
