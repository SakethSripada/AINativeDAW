#pragma once

#include "ui/controls/Button.h"
#include "ui/devices/displays/ResponsePicture.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** A wide picture of the space, with what is chosen above it and what is turned below. */
class ConvolutionFace final : public DeviceFace
{
public:
    explicit ConvolutionFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 800, 500 }; }
    int dockedWidth() const override                    { return 500; }
    void refresh() override;

private:
    ResponsePicture picture { device };
    Button file { "A recording of a space of your own: open or remove. It can also be dropped on the picture.", Icon::folder, "Own file", Button::Face::solid };

    void layOut (Page, juce::Point<int>) override;
};
}
