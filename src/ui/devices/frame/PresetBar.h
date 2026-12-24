#pragma once

#include "ui/controls/Button.h"
#include "ui/devices/ShownDevice.h"

namespace daw::ui
{
/** Puts the next or the last preset of the same category into a device, and lets an instrument be heard when nothing plays. */
void stepPreset (Workspace&, int device, int by);

/** Which preset a device was given, with arrows to the ones beside it. A click on the name opens the list. A dot after
    the name says that the settings were changed since. */
class PresetBar final : public juce::Component, public HintSource, public juce::SettableTooltipClient
{
public:
    /** In the chain it is narrow: the arrows stand at its ends and the name in the middle. */
    PresetBar (ShownDevice&, bool isNarrow);

    void refresh();
    const juce::String& name() const                    { return shownName; }
    bool isChanged() const                              { return hasChanged; }

    void resized() override;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override  { repaint(); }
    void mouseExit (const juce::MouseEvent&) override   { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    ShownDevice& device;
    const bool isNarrow;
    Button before { "The preset before", Icon::chevronLeft }, after { "The next preset", Icon::chevronRight };
    juce::String shownName;
    bool hasChanged = false, isRead = false;
    std::vector<float> values, preset;                  // those it has, and those that the preset would give it; empty if they aren't known

    void readPreset();
};
}
