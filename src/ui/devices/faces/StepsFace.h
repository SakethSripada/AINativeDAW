#pragma once

#include "ui/devices/displays/StepRows.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** Six rows of steps as wide as the window, with how strongly each is applied at its end. */
class StepsFace final : public DeviceFace
{
public:
    explicit StepsFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 880, 500 }; }
    int dockedWidth() const override                    { return 560; }
    void refresh() override;
    void paint (juce::Graphics&) override;

private:
    StepRows rows { device };

    void layOut (Page, juce::Point<int>) override;
};
}
