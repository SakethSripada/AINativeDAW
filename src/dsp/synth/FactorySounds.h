#pragma once

#include "dsp/core/BuiltOnDemand.h"
#include "dsp/sample/SampleBuffer.h"
#include <array>
#include <string_view>

namespace daw::dsp
{
/** The built-in sounds of the sample and the grain oscillator, generated in code so that presets
    need no files. Those with a pitch are made at middle C. Like the tables, each is built when it is
    first needed and then shared. */
class FactorySounds
{
public:
    // Projects save positions in this list, so entries may only be added at the end.
    static constexpr std::array<std::string_view, 20> names {
        "Struck glass", "Steel string", "Felt hammer", "Wood bar", "Gong", "Singing bowl", "Nylon pluck", "Kalimba",
        "Choir", "Bowed ensemble", "Reed organ", "Low brass", "Blown bottle", "Talking voice", "Harmonic climb", "Worn tape",
        "Rain", "Surf", "Sparks", "Engine" };

    /** The key that plays them as they were made. */
    static constexpr int root = 60;

    static const FactorySounds& shared();

    /** Builds what isn't there yet, so not for the audio thread. */
    const SampleBuffer& sound (int index) const             { return sounds.get (index); }

    /** For the audio thread: null if it isn't built yet, and then a worker builds it. */
    const SampleBuffer* soundIfReady (int index) const      { return sounds.ifReady (index); }

private:
    FactorySounds();

    BuiltOnDemand<SampleBuffer> sounds;
};
}
