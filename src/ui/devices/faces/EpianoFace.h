#pragma once

#include "ui/devices/displays/TineDisplay.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
class EpianoFace final : public DeviceFace
{
public:
    explicit EpianoFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 820, 500 }; }
    int dockedWidth() const override                    { return 780; }
    void refresh() override;

private:
    TineDisplay display { device };

    void layOut (Page, juce::Point<int>) override;
};
}
