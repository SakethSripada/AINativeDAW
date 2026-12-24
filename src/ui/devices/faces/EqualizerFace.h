#pragma once

#include "ui/devices/eq/EqBandCard.h"
#include "ui/devices/faces/DeviceFace.h"

namespace daw::ui
{
/** The graph fills the device, and below it is the band that was chosen in it. */
class EqualizerFace final : public DeviceFace
{
public:
    explicit EqualizerFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 820, 510 }; }
    int dockedWidth() const override                    { return 500; }
    bool isOnSimplePage (std::string_view id, const std::vector<std::string>& shown) const override;
    void refresh() override;
    void paint (juce::Graphics&) override;

    EqGraph& curve()                                    { return graph; }

private:
    EqGraph graph { device };
    std::unique_ptr<EqBandCard> card;                   // none while no band is chosen
    juce::Rectangle<int> cardArea;
    EqBandTabs tabs;
    Button previous { "Band before", Icon::chevronLeft }, next { "Band after", Icon::chevronRight }, another { "New band", Icon::plus, "Band" };
    Dropdown rangeChoice { "Range of the graph" }, compare { "Compare with" };
    std::vector<int> comparable;                        // devices that can be compared with, as listed

    void layOut (Page, juce::Point<int> size) override;
    void showCard();
    void go (int by);
    void updateComparable();
};
}
