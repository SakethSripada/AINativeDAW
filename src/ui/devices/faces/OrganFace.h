#pragma once

#include "ui/devices/displays/DrawbarDisplay.h"
#include "ui/devices/displays/OrganKeys.h"
#include "ui/devices/faces/ChoiceGrid.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
class OrganFace final : public DeviceFace
{
public:
    explicit OrganFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 860, 550 }; }
    int dockedWidth() const override                    { return 780; }
    void refresh() override;

private:
    DrawbarDisplay bars { device };
    OrganKeys keys { device };
    ChoiceGrid percussion, vibrato;

    void layOut (Page, juce::Point<int>) override;
    void putPercussion (juce::Rectangle<int>);
    void putVibrato (juce::Rectangle<int>);
};
}
