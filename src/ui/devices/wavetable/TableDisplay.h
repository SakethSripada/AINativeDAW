#pragma once

#include "dsp/synth/Wavetable.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/wavetable/ModulatedValue.h"
#include "ui/support/FileDialog.h"

namespace daw::ui
{
/** A text of a built-in device, and what is wrong with it. */
juce::String textOfDevice (const ShownDevice&, const std::string& id, std::string* error = nullptr);

/** The table of an oscillator as a landscape of waves, and the one that plays, warped as it is heard.
    An audio file can be dropped on it to become a table. */
class TableDisplay final : public DeviceDisplay, public juce::FileDragAndDropTarget
{
public:
    /** With `motion`, the bright wave goes where modulation takes it while notes sound. */
    TableDisplay (ShownDevice& d, int oscillator, ModulatedValue* m = nullptr)
        : DeviceDisplay (d), number (oscillator), prefix ("osc" + std::to_string (oscillator) + "."), motion (m) { keepLayers (0.0f); }

    void refresh() override;
    void resized() override                                 { landscape.invalidate(); DeviceDisplay::resized(); }
    void release() override                                 { landscape.release(); DeviceDisplay::release(); }
    void paintOverChildren (juce::Graphics&) override;

    /** Whether the user's own table plays, instead of a built-in one. */
    bool isOwn() const                                      { return own != nullptr; }
    /** Of the wave that is drawn brightly, from 0 to 1. */
    float position() const                                  { return shownPosition; }

    /** Opening a file, writing a formula, saving, and going back to the built-in tables. */
    void showMenu();

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override    { isDropTarget = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override               { isDropTarget = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    static constexpr int points = 128;
    struct Row { float x, y, width, reach; };

    const int number;
    const std::string prefix;
    ModulatedValue* const motion;
    SoundingNotes notes { 4.0 };
    std::shared_ptr<const dsp::Wavetable> own;
    const dsp::Wavetable* drawnTable = nullptr;
    juce::String caption;                           // where the user's table comes from, or what is wrong with it
    bool isDropTarget = false;
    FileDialog fileDialog;
    PictureLayer landscape;                         // kept while anything but the table changes
    std::array<float, points> wave {};
    float shownPosition = -1.0f;

    const dsp::Wavetable& table() const;
    void use (const juce::String& file, const juce::String& formula);
    void showAt (float position);
    Row rowAt (float place) const;
    template <class SampleAt> juce::Path lineAt (const Row&, SampleAt&&) const;

    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void drawGround (juce::Graphics&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    void drawLandscape (juce::Graphics&) const;
};
}
