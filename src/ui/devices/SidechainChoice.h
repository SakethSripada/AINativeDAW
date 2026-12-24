#pragma once

#include "ui/controls/Choice.h"
#include "ui/devices/ShownDevice.h"

namespace daw::ui
{
/** The track that a device listens to in place of its own input. */
class SidechainChoice final : public juce::Component
{
public:
    /** A label of "" leaves the menu alone, and `whenNone` says what it means that nothing is chosen. */
    explicit SidechainChoice (ShownDevice& d, juce::String l = "Sidechain", juce::String whenNone = "None")
        : device (d), label (std::move (l)), wordForNone (std::move (whenNone))
    {
        addAndMakeVisible (dropdown);
        dropdown.onChange = [this] (int id) { device.setProperty ("sidechain", id == none ? "none" : toJuce (trackRef (id).toString())); };
        refresh();
    }

    /** Once per frame while it is showing. */
    void refresh();
    bool isUsed() const                                 { return shownSource != none; }

    /** Pages of a device call it by different names. */
    void setWords (juce::String newLabel, juce::String whenNone);
    void resized() override                             { dropdown.setBounds (getLocalBounds().withTrimmedLeft (labelWidth())); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (color::text2);
        drawText (g, label, TextStyle::body, getLocalBounds().withWidth (labelWidth()));
    }

private:
    static constexpr int none = -1;

    ShownDevice& device;
    juce::String label, wordForNone;
    Dropdown dropdown { "Sidechain" };
    std::vector<int> shownTracks;
    std::vector<juce::String> shownNames;
    int shownSource = 0;

    int labelWidth() const                              { return label.isEmpty() ? 0 : juce::roundToInt (textWidth (label, TextStyle::body)) + 10; }
};
}
