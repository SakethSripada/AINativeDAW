#pragma once

#include "ui/devices/displays/ArpSteps.h"
#include "ui/devices/displays/NotesDisplay.h"

namespace daw::ui
{
/** The notes that an arpeggiator plays for a held chord, one column for each step and one row for each pitch, and below
    them the steps of its pattern. While it plays, the step that sounds is lit. */
class ArpNotes final : public DeviceDisplay
{
public:
    explicit ArpNotes (ShownDevice&);

    void refresh() override;
    void resized() override;

    /** Names of the notes at the side, for which there is no room in the chain. */
    void setHasLabels (bool l)                              { if (std::exchange (hasLabels, l) != l) resized(); }
    ArpSteps& pattern()                                     { return steps; }
    const std::vector<NoteOut>& notes() const               { return result; }
    /** How many steps go into a beat, or per second if it runs freely. */
    static double stepsPerBeat (const ShownDevice&, double tempo);

private:
    ArpSteps steps { device };
    std::vector<NoteOut> result;
    std::vector<int> rows;                                  // pitches from low to high
    juce::String context;                                   // what the notes depend on besides the parameters
    int litColumn = -1;
    bool hasLabels = true;

    double tempo() const                                    { return device.workspace.scene.tempoAt (device.workspace.transport.position()); }
    juce::Rectangle<float> grid() const;
    juce::Rectangle<float> rowArea (int row) const;
    juce::Rectangle<float> boxOf (const NoteOut&) const;
    void work();
    void followSounding();

    void valuesChanged() override                           { work(); }
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
};
}
