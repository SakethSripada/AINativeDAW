#pragma once

#include "ui/devices/ParameterControls.h"
#include "ui/modulation/ModulationActions.h"
#include "ui/modulation/SourceChip.h"

namespace daw::ui
{
/** A macro as people meet it: a large knob, its value, and its name, which can be dragged onto what it should move. */
class MacroKnob final : public ParameterControl
{
public:
    static constexpr int cellWidth = 84, cellHeight = 94;

    explicit MacroKnob (std::unique_ptr<ShownDevice>);

    void refresh() override;
    std::optional<AutomationKey> modulationKey() const override     { return keyIfMovable(); }
    Knob& face()                            { return knob; }
    SourceChip& handle()                    { return chip; }

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    const std::unique_ptr<ShownDevice> shown;
    Knob knob;
    SourceChip chip;
};

/** What a track's sound is, before its devices: the preset, its macros in large knobs, and everything that moves by
    itself. Each of these can be dragged onto any knob. */
class SoundPanel final : public juce::Component
{
public:
    explicit SoundPanel (Workspace&);
    ~SoundPanel() override;

    std::function<void (int modulator)> onChoose;
    std::function<void (int modulator, juce::Point<int> screenPosition)> onDrag;
    std::function<void()> onDrop;

    /** After the project or the track changed. */
    void show (int channel);
    void refresh();                         // once per frame
    void setChosen (int modulator);

    int idealWidth() const;
    MacroKnob* macro (int modulator) const;
    SourceChip* chip (int modulator) const; // of a macro too

    /** Loads the preset before or after the one there is, and plays it if the song stands still. */
    void stepPreset (int by);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;

private:
    Workspace& workspace;
    int channel = 0, instrument = 0, chosen = 0;
    juce::String presetName;                // as it was loaded, or empty
    Button name { "Choose a preset", Icon::chevronDown, " " }, before { "Preset before", Icon::chevronLeft }, after { "Next preset", Icon::chevronRight },
           add { "Add movement", Icon::plus, "Add movement", Button::Face::solid };
    std::vector<int> shownNumbers;
    std::vector<std::unique_ptr<MacroKnob>> macros;
    std::vector<std::unique_ptr<SourceChip>> chips;
    juce::Component content;                // the chips
    juce::Viewport viewport;

    int numColumns() const;
    void connect (SourceChip&);
    void showTypes();
};
}
