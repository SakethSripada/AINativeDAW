#pragma once

#include "Modulation.h"
#include "WavetablePages.h"
#include "ui/controls/Choice.h"

namespace daw::ui
{
/** Oscillators on the left, filters in the middle, and on the right the sources of modulation,
    which are dragged onto the knobs that they should move. */
class WavetableView final : public DeviceView
{
public:
    explicit WavetableView (std::unique_ptr<ShownDevice>);
    ~WavetableView() override;

    int idealWidth() const override         { return 1146; }
    void refresh() override;
    void resized() override;
    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;

    SourceChip* chip (int source) const;

    /** The page of a sound source: three oscillators, the sample, the grains, then sub and noise. */
    void showSound (int page)                               { oscillators.show (page); }

private:
    /** Pages in one place, with tabs above. */
    struct Stack
    {
        Segmented tabs;
        std::vector<std::unique_ptr<ControlGroup>> pages;
        void show (int page);
        void refresh();
        void setBounds (juce::Rectangle<int>);
    };

    ModulationMap modulation { device };
    Stack oscillators, filters;
    std::vector<std::unique_ptr<SourceChip>> chips;
    std::vector<std::unique_ptr<ControlGroup>> sourcePages;     // four envelopes, six LFOs, then the macros
    ModulationList list { device, modulation };
    Button listButton { "All modulation", Icon::none, "List", Button::Face::cell };
    std::vector<ParameterKnob*> knobs;
    int shownSource = dsp::wavetable::source::envelope;
    bool isListShown = false;
    juce::Rectangle<int> sourceArea;        // the group that the chips and the list button are cells of

    struct Connecting { int source = 0; juce::Point<int> at; ParameterKnob* over = nullptr; };
    std::optional<Connecting> connecting;

    void add (Stack&);
    void collectKnobs (juce::Component&);
    void showSource (int source, bool asList);
    int pageOf (int source) const;
    void dragSource (int source, juce::Point<int> screenPosition);
    void dropSource();
};
}
