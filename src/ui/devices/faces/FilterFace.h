#pragma once

#include "ui/devices/SidechainChoice.h"
#include "ui/devices/displays/FilterCurve.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The curve of the filter, and what moves it. In the chain and on the simple page it has only what the chosen model uses. */
class FilterFace final : public DeviceFace
{
public:
    explicit FilterFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 800, 480 }; }
    int dockedWidth() const override                    { return 660; }
    void refresh() override;

private:
    FilterCurve curve { device };
    SidechainChoice sidechain { device };
    int arranged = -1;                                  // the model and switches that the controls stand for

    int arrangement() const;
    bool hasTypes() const;                              // else it is a comb or a voice
    /** The knob that only some models have; empty for the others. */
    std::string_view ownKnob() const;
    void layOut (Page, juce::Point<int> size) override;
};
}
