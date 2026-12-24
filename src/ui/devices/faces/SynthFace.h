#pragma once

#include "ui/devices/faces/DeviceFace.h"
#include "ui/devices/wavetable/SourceStrip.h"
#include "ui/devices/wavetable/WavetablePages.h"

namespace daw::ui
{
/** What the faces of all instruments on the shared synth engine have in common. Their full page has a tab for each part,
    because no window has room for four hundred settings: first the instrument's own, then filters, envelopes, LFOs and
    connections. The sources of modulation stand above, to be dragged onto knobs. */
class SynthFace : public DeviceFace
{
public:
    juce::Point<int> windowSize() const override        { return { 880, 570 }; }
    void refresh() override;
    void paintOverChildren (juce::Graphics& g) override { sources.paintOver (g); }
    bool cancelDrag() override                          { return sources.cancelDrag() || DeviceFace::cancelDrag(); }

    int numParts() const override                       { return (int) parts.size(); }
    void showPart (int) override;

    SourceStrip& strip()                                { return sources; }

protected:
    struct Part { const char* name; const char* help; };
    using Pages = std::vector<std::unique_ptr<ControlGroup>>;

    SynthFace (std::unique_ptr<ShownDevice>, const dsp::polysynth::ParameterTable&, std::vector<Part> own, Part envelopes);

    ModulationMap modulation;
    SourceStrip sources { modulation, *this };
    std::function<void()> onModulation;                 // the settings or the connections have changed

    /** The instrument's own parts, each made when it is first shown. */
    virtual Pages makePart (int part) = 0;
    virtual void layOutPart (int part, Pages&) = 0;

    /** Of the full page. */
    void layOutParts();
    /** A page in a group with a title. */
    void putPage (ControlGroup&, juce::Rectangle<int> group, const char* title);
    static constexpr int partTop = 78, partHeight = 448, partWidth = 856;

    /** Lets the synth's own sources move the knobs of a page. */
    void attachKnobs (juce::Component&);

private:
    enum Shared { filters, envelopes, lfos, connections, numShared };

    const int numOwn;
    Segmented tabs;
    std::vector<Pages> parts;
    std::vector<ParameterKnob*> knobs;                  // of all pages that were made
    std::vector<float> lastValues;

    static std::vector<Segmented::Option> optionsFor (std::vector<Part> own, Part envelopes);
    Pages makeShared (Shared);
    void layOutShared (Shared, Pages&);
    void putGrid (Pages&, int columns, const char* const* titles);
};
}
