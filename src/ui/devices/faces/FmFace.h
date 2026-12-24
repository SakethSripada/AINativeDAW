#pragma once

#include "ui/devices/faces/FmPages.h"
#include "ui/devices/faces/SynthFace.h"
#include "ui/devices/fm/AlgorithmDisplay.h"

namespace daw::ui
{
/** The FM synth: the picture of its operators beside the one that is chosen. */
class FmFace final : public SynthFace
{
public:
    explicit FmFace (std::unique_ptr<ShownDevice>);

    int dockedWidth() const override                    { return 800; }
    void refresh() override;

    AlgorithmDisplay& algorithm()                       { return picture; }

private:
    enum class Own { tones, envelopes, keys, matrix };

    AlgorithmDisplay picture { device };
    Dropdown ready { "Ready algorithms" };
    std::array<std::unique_ptr<OperatorPanel>, (std::size_t) dsp::fm::numOperators> panels;     // each made when it is first shown

    OperatorPanel& panel (int index);
    Pages makePart (int) override;
    void layOutPart (int, Pages&) override;
    void layOut (Page, juce::Point<int>) override;
};
}
