#pragma once

#include "sampled/Packs.h"
#include "sampled/SfzText.h"
#include "ui/controls/Button.h"
#include "ui/devices/ShownDevice.h"
#include "ui/support/FileDialog.h"

namespace daw::ui
{
/** The button that names the recorded instrument and has all sounds in its menu, with arrows to the next ones. It also
    knows who recorded the sound and which keys it has, for the drawing beside it. */
class SoundPicker final : public juce::Component, public HintSource
{
public:
    explicit SoundPicker (ShownDevice&);

    void refresh();
    void resized() override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    void openMenu();
    /** An SFZ file, a SoundFont, or recordings. */
    static bool isInterestedInFileDrag (const juce::StringArray&);

    /** An SFZ file plays from where it is. Anything else becomes a sound pack first. */
    void use (const juce::StringArray& files);
    /** Goes through the installed sounds in the order of the menu. */
    void step (int by);

    juce::String title() const                          { return name.isNotEmpty() ? name : hasPacks ? "Choose a sound" : "Get sounds"; }
    juce::String message() const                        { return problem; }
    /** What is wrong, who made the sound, or how to get one. */
    juce::String text() const;
    /** What kind of instrument it is, as its pack says; empty for a file. */
    const juce::String& category() const                { return kind; }
    /** "A0 to C8", or empty without a sound. */
    juce::String keyRange() const;

private:
    ShownDevice& device;
    std::string soundId, file;                          // as the device has them
    juce::String name, about, problem, kind;
    std::shared_ptr<const sampled::SfzSound> sound;
    bool isFirst = true, hasPacks = true;
    FileDialog fileDialog;

    Button choose { "Choose a sound", Icon::chevronDown, "Choose a sound", Button::Face::solid };
    Button previous { "Previous sound", Icon::chevronLeft }, next { "Next sound", Icon::chevronRight };

    void describe();
    void openPackFolder();
    void openChooser (bool isImport);
    void pick (const std::string& newSound, const std::string& newFile);
};
}
