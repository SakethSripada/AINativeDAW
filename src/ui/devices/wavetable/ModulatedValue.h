#pragma once

#include "dsp/synth/SynthPatch.h"
#include "ui/devices/displays/SoundingNotes.h"
#include "ui/devices/wavetable/Modulation.h"

namespace daw::ui
{
/** Where the synth's own sources take a parameter while a note sounds, for drawings that move with it. Works it out with
    the synth's envelopes and LFOs from the age of the note. A free LFO goes at its own speed, but from its own start. */
class ModulatedValue
{
public:
    ModulatedValue (ShownDevice&, const ModulationMap&);

    /** Whenever the settings or the connections have changed, before the drawings are refreshed. */
    void update();

    /** Whether something other than macros, which stand still, moves it. */
    bool isMoving (std::string_view parameterId) const;

    /** With a note, or as it is before one. */
    float at (std::string_view parameterId, const SoundingNotes::Note* = nullptr) const;

private:
    static constexpr double rate = 1000.0;              // steps in a second, as fine as a drawing can show
    ShownDevice& device;
    const ModulationMap& map;
    dsp::polysynth::Patch patch;
    std::array<dsp::PointCurve, (std::size_t) dsp::polysynth::numLfos> curves;

    float sourceAt (int source, const SoundingNotes::Note*) const;
    bool standsStill (int source) const                 { return source >= dsp::polysynth::source::macro && source < dsp::polysynth::source::velocity; }
};
}
