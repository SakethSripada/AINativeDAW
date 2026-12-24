#pragma once

#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SampleOutline.h"
#include "ui/support/FileDialog.h"

namespace daw::ui
{
/** The sound that the synth's sample or its grains are cut from, with the places in it to drag. An
    audio file can be dropped on it to take its place. */
class SoundDisplay final : public DeviceDisplay, public juce::FileDragAndDropTarget
{
public:
    enum Kind { sample, grains };
    SoundDisplay (ShownDevice& d, Kind k) : DeviceDisplay (d), kind (k), prefix (k == sample ? "sample." : "grain.") {}

    void refresh() override;
    void paintOverChildren (juce::Graphics&) override;

    /** Whether a sound of the user's plays, instead of a built-in one. */
    bool isOwn() const                                      { return own != nullptr; }

    /** Opening a file, and going back to the built-in sounds. */
    void showMenu();

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override    { isDropTarget = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override               { isDropTarget = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    const Kind kind;
    const std::string prefix;
    std::shared_ptr<const dsp::SampleBuffer> own, shown;    // the built-in one is made on another thread, so it may take a moment
    juce::String caption;
    bool isDropTarget = false;
    SampleOutline outline;
    FileDialog fileDialog;

    void use (const juce::String& file);
    float xOf (double percent) const                        { return (float) (percent * 0.01 * getWidth()); }

    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};
}
