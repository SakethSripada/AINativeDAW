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
        dropdown.onChange = [this] (int id) { choose (id); };
        refresh();
    }

    /** Once per frame while it is showing. */
    void refresh();
    juce::String shownText() const                      { return dropdown.shownText(); }
    bool isUsed() const                                 { return shownSource != none; }

    /** Pages of a device call it by different names. */
    void setWords (juce::String newLabel, juce::String whenNone);
    /** For a device that listens to another track only while one of its settings says so. Choosing a track sets it to
        `heard`, and choosing none back to `own`, in one step. */
    void setSwitch (std::string setting, int own, int heard)        { listening = { std::move (setting), own, heard }; refresh(); }
    /** Why it can't be used, for its tooltip. */
    void setReasonWhenDisabled (juce::String r)         { dropdown.setReasonWhenDisabled (std::move (r)); }
    void enablementChanged() override                   { dropdown.setEnabled (isEnabled()); repaint(); }
    void resized() override                             { dropdown.setBounds (getLocalBounds().withTrimmedLeft (labelWidth())); }
    void paint (juce::Graphics& g) override
    {
        g.setColour (isEnabled() ? color::text2 : color::textOff);
        drawText (g, label, TextStyle::body, getLocalBounds().withWidth (labelWidth()));
    }

private:
    static constexpr int none = -1;

    ShownDevice& device;
    juce::String label, wordForNone;
    Dropdown dropdown { "Sidechain" };
    std::vector<int> shownTracks;
    std::vector<juce::String> shownNames { juce::String() };      // unlike any list, so that the menu is also filled without other tracks
    int shownSource = 0;
    struct Listening { std::string setting; int own = 0, heard = 0; } listening;

    void choose (int track);
    int labelWidth() const                              { return label.isEmpty() ? 0 : juce::roundToInt (textWidth (label, TextStyle::body)) + 10; }
};
}
