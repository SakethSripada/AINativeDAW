#pragma once

#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/CharacterCurve.h"
#include "ui/devices/displays/NeedleMeter.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** A lit meter with a needle beside the last seconds, and few knobs. */
class CharacterFace final : public DeviceFace
{
public:
    explicit CharacterFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 800, 500 }; }
    int dockedWidth() const override                    { return 500; }
    void refresh() override;
    void paint (juce::Graphics&) override;

private:
    NeedleMeter needle { device, 0 };
    CompressorHistory history { device, characterBehavior() };
    CharacterCurve curve { device };
    SidechainChoice sidechain { device };
    juce::Rectangle<int> about;                         // where words about the model stand
    juce::String shownAbout, shownTimes;

    void layOut (Page, juce::Point<int>) override;
};
}
