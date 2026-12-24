#pragma once

#include "dsp/control/Lfo.h"
#include "dsp/synth/Wavetable.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/MeasuredResponse.h"
#include "ui/support/FileDialog.h"

namespace daw::ui
{
/** A text of a built-in device, and what is wrong with it. */
juce::String textOfDevice (const ShownDevice&, const std::string& id, std::string* error = nullptr);

/** The table of an oscillator as a stack of waves, and the one that plays, warped as it is heard.
    An audio file can be dropped on it to become a table. */
class TableDisplay final : public DeviceDisplay, public juce::FileDragAndDropTarget
{
public:
    TableDisplay (ShownDevice& d, int oscillator) : DeviceDisplay (d), number (oscillator), prefix ("osc" + std::to_string (oscillator) + ".") {}

    void refresh() override;
    void paintOverChildren (juce::Graphics&) override;

    /** Whether the user's own table plays, instead of a built-in one. */
    bool isOwn() const                                      { return own != nullptr; }

    /** Opening a file, writing a formula, saving, and going back to the built-in tables. */
    void showMenu();

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override    { isDropTarget = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override               { isDropTarget = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    const int number;
    std::shared_ptr<const dsp::Wavetable> own;
    juce::String caption;                           // where the user's table comes from, or what is wrong with it
    bool isDropTarget = false;
    FileDialog fileDialog;

    const dsp::Wavetable& table() const;
    void use (const juce::String& file, const juce::String& formula);

    static constexpr int points = 128;
    static constexpr int stacked = 12;

    const std::string prefix;
    std::array<float, points> wave {};

    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

/** What one of the synth's filters lets through. */
class SynthFilterCurve final : public DeviceDisplay
{
public:
    SynthFilterCurve (ShownDevice& d, int filter) : DeviceDisplay (d), prefix ("filter" + std::to_string (filter) + ".") {}

private:
    const std::string prefix;
    MeasuredResponse response;
    juce::Path line;

    void valuesChanged() override;
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
};

/** One cycle of an LFO with a fixed shape. */
class LfoDisplay final : public DeviceDisplay
{
public:
    LfoDisplay (ShownDevice& d, int lfo) : DeviceDisplay (d), prefix ("lfo" + std::to_string (lfo) + ".") {}

    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override     { return { "LFO", { { "Shape: Curve", "Draw your own" } } }; }

private:
    const std::string prefix;

    void draw (juce::Graphics&) override;
};
}
