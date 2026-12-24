#pragma once

#include "Modulation.h"
#include "WavetablePages.h"
#include "ui/controls/Choice.h"

namespace daw::ui
{
/** The view of an instrument on the shared synth engine. What makes its sound is on the left, for the
    class that derives from this, then follow the filters, and on the right the sources of modulation,
    which are dragged onto the knobs that they should move. */
class SynthView : public DeviceView
{
public:
    SynthView (std::unique_ptr<ShownDevice>, const dsp::polysynth::ParameterTable&, int ownWidth);
    ~SynthView() override;

    int idealWidth() const override         { return ownWidth + 706; }
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;

    SourceChip* chip (int source) const;

protected:
    /** Pages in one place, with tabs above. */
    struct Stack
    {
        Segmented tabs;
        std::vector<std::unique_ptr<ControlGroup>> pages;
        void show (int page);
        void refresh();
        void setBounds (juce::Rectangle<int>);
    };

    void add (Stack&);

    /** Where the class that derives from this puts what it adds. */
    juce::Rectangle<int> ownArea() const;

    /** Lets sources be dropped on all knobs there are. Call at the end of the constructor. */
    void attachKnobs();

    ModulationMap modulation;

private:
    const int ownWidth;
    Stack filters;
    std::vector<std::unique_ptr<SourceChip>> chips;
    std::vector<std::unique_ptr<ControlGroup>> sourcePages;     // four envelopes, six LFOs, then the macros
    ModulationList list { device, modulation };
    Button listButton { "All modulation", Icon::none, "List", Button::Face::cell };
    std::vector<ParameterKnob*> knobs;
    int shownSource = dsp::polysynth::source::envelope;
    bool isListShown = false;
    juce::Rectangle<int> sourceArea;        // the group that the chips and the list button are cells of

    struct Connecting { int source = 0; juce::Point<int> at; ParameterKnob* over = nullptr; };
    std::optional<Connecting> connecting;

    void collectKnobs (juce::Component&);
    void showSource (int source, bool asList);
    int pageOf (int source) const;
    void dragSource (int source, juce::Point<int> screenPosition);
    void dropSource();
};
}
