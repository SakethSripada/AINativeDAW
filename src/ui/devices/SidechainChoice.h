#pragma once

#include "ui/controls/Choice.h"
#include "ui/devices/ShownDevice.h"

namespace daw::ui
{
/** The track that a device listens to in place of its own input. */
class SidechainChoice final : public juce::Component
{
public:
    explicit SidechainChoice (ShownDevice& d) : device (d)
    {
        addAndMakeVisible (dropdown);
        dropdown.onChange = [this] (int id) { device.setProperty ("sidechain", id == none ? "none" : toJuce (trackRef (id).toString())); };
        refresh();
    }

    /** Once per frame while it is showing. */
    void refresh();
    bool isUsed() const                                 { return shownSource != none; }

    void resized() override                             { dropdown.setBounds (getLocalBounds().withTrimmedLeft (labelWidth)); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colour::text2);
        drawText (g, "Sidechain", TextStyle::body, getLocalBounds().withWidth (labelWidth));
    }

private:
    static constexpr int none = -1, labelWidth = 62;

    ShownDevice& device;
    Dropdown dropdown { "Sidechain" };
    std::vector<int> shownTracks;
    std::vector<juce::String> shownNames;
    int shownSource = 0;
};
}
