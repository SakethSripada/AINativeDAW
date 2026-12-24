#pragma once

#include "ui/devices/faces/DeviceFace.h"
#include "ui/devices/faces/FmPages.h"
#include "ui/devices/fm/AlgorithmDisplay.h"
#include "ui/devices/wavetable/SourceStrip.h"

namespace daw::ui
{
/** The FM synth. Its full page has a tab for each part, because no window has room for four hundred settings. */
class FmFace final : public DeviceFace
{
public:
    explicit FmFace (std::unique_ptr<ShownDevice>);

    juce::Point<int> windowSize() const override        { return { 880, 570 }; }
    int dockedWidth() const override                    { return 800; }
    void refresh() override;
    void paintOverChildren (juce::Graphics& g) override { sources.paintOver (g); }
    bool cancelDrag() override                          { return sources.cancelDrag() || DeviceFace::cancelDrag(); }

    int numParts() const override                       { return (int) parts.size(); }
    void showPart (int) override;

    AlgorithmDisplay& algorithm()                       { return picture; }
    SourceStrip& strip()                                { return sources; }

private:
    enum Part { tones, envelopes, keys, matrix, filters, modulators, lfos, connections, count };

    ModulationMap modulation;
    SourceStrip sources { modulation, *this };
    AlgorithmDisplay picture { device };
    Dropdown ready { "Ready algorithms" };
    Segmented tabs;
    std::array<std::unique_ptr<OperatorPanel>, (std::size_t) dsp::fm::numOperators> panels;     // each made when it is first shown
    std::array<std::vector<std::unique_ptr<ControlGroup>>, (std::size_t) count> parts;      // and so are these
    std::vector<ParameterKnob*> knobs;                  // of all that were made

    OperatorPanel& panel (int index);
    void attachKnobs (juce::Component&);
    void makePart (Part);
    void layOut (Page, juce::Point<int>) override;
    void layOutPart (Part);
};
}
