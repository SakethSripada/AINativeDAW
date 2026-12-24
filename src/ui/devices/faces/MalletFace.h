#pragma once

#include "ui/devices/displays/StrikeDisplay.h"
#include "ui/devices/faces/ChoiceGrid.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
class MalletFace final : public DeviceFace
{
public:
    explicit MalletFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 820, 520 }; }
    int dockedWidth() const override                    { return 740; }
    void refresh() override;

private:
    StrikeDisplay display { device };
    ChoiceGrid models;
    ParameterChoice modelMenu { device, "model", {} };      // in the chain, where the grid has no room

    void layOut (Page, juce::Point<int>) override;
};
}
