#pragma once

#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SoundingNotes.h"
#include "ui/devices/sampled/SoundPicker.h"

namespace daw::ui
{
/** The recorded instrument on a stage, as its family looks: a grand piano, or a neck with strings. The strings of the
    notes that sound light up. A click chooses another sound, and files can be dropped on it. */
class StageDisplay final : public DeviceDisplay, public juce::FileDragAndDropTarget
{
public:
    StageDisplay (ShownDevice& d, SoundPicker& p) : DeviceDisplay (d), picker (p)    { keepLayers (0.0f); }

    enum class Family { piano, guitar, bass, bowed, other };
    static Family familyOf (const juce::String& category);

    void refresh() override;
    void resized() override;
    void paintOverChildren (juce::Graphics&) override;
    Hint hintAt (juce::Point<int> p, juce::ModifierKeys keys) override  { return picker.hintAt (p, keys); }

    bool isInterestedInFileDrag (const juce::StringArray& files) override   { return picker.isInterestedInFileDrag (files); }
    void fileDragEnter (const juce::StringArray&, int, int) override    { isDropTarget = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override               { isDropTarget = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

    /** A string, how far its note has it sound along, and how bright it is in steps. */
    struct Lit { int string = 0; float from = 0.0f; int step = 0; bool operator== (const Lit&) const = default; };
    const std::vector<Lit>& litStrings() const                          { return lit; }

private:
    static constexpr int pianoStrings = 46, steps = 16;
    SoundPicker& picker;
    SoundingNotes notes { 1.2 };
    std::vector<Lit> lit;
    juce::String shownTitle, shownText, shownCategory;
    juce::Rectangle<float> scene;                       // of the instrument
    bool isDropTarget = false;

    Family family() const                               { return familyOf (shownCategory); }
    int numStrings() const;
    Lit stringOf (const SoundingNotes::Note&) const;
    juce::Line<float> lineOf (int string, float from) const;
    juce::Rectangle<int> wordsArea() const;

    void press (const juce::MouseEvent& e) override     { if (! e.mods.isPopupMenu()) picker.openMenu(); }
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    void drawPiano (juce::Graphics&) const;
    void drawNeck (juce::Graphics&) const;
    void drawSign (juce::Graphics&) const;
};
}
