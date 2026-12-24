#pragma once

#include "sampled/Packs.h"
#include "sampled/SfzText.h"
#include "ui/controls/Button.h"
#include "ui/devices/ShownDevice.h"
#include "ui/support/FileDialog.h"

namespace daw::ui
{
/** Which recorded instrument plays, who recorded it, and the keys it has. If the sound isn't
    installed, it says so. Files can be dropped on it. */
class SoundPicker final : public juce::Component, public juce::FileDragAndDropTarget, public HintSource
{
public:
    explicit SoundPicker (ShownDevice&);

    void refresh();
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    void mouseDown (const juce::MouseEvent&) override                   { openMenu(); }
    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override    { isDropTarget = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override               { isDropTarget = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

    /** An SFZ file plays from where it is. Anything else becomes a sound pack first. */
    void use (const juce::StringArray& files);
    /** Goes through the installed sounds in the order of the menu. */
    void step (int by);

    juce::String title() const                          { return name.isNotEmpty() ? name : hasPacks ? "Choose a sound" : "Get sounds"; }
    juce::String message() const                        { return problem; }
    /** What stands on the display: what is wrong, who made the sound, or how to get one. */
    juce::String text() const;

private:
    ShownDevice& device;
    std::string soundId, file;                          // as the device has them
    juce::String name, about, problem;
    std::shared_ptr<const sampled::SfzSound> sound;
    bool isDropTarget = false, isFirst = true, hasPacks = true;
    FileDialog fileDialog;

    Button choose { "Choose a sound", Icon::chevronDown, "Choose a sound", Button::Face::solid };
    Button previous { "Previous sound", Icon::chevronLeft }, next { "Next sound", Icon::chevronRight };

    juce::Rectangle<int> display() const                { return getLocalBounds().withTrimmedTop (size::controlHeight + 6); }
    void describe();
    void openMenu();
    void openPackFolder();
    void openChooser (bool isImport);
    void pick (const std::string& newSound, const std::string& newFile);
    void drawKeys (juce::Graphics&, juce::Rectangle<int>) const;
};
}
