#pragma once

#include "SynthView.h"

namespace daw::ui
{
/** The wavetable synth: its oscillators beside the filters and sources that every synth has. */
class WavetableView final : public SynthView
{
public:
    explicit WavetableView (std::unique_ptr<ShownDevice>);

    void refresh() override;
    void resized() override;

    /** The page of a sound source: three oscillators, the sample, the grains, then sub and noise. */
    void showSound (int page)                               { oscillators.show (page); }

private:
    Stack oscillators;
};
}
