#pragma once

#include "dsp/Processor.h"
#include <memory>

namespace daw::dsp
{
class Wavetable;

/** A polyphonic wavetable synthesizer: two unison oscillators with warp and cross-modulation,
    a sub, noise, two filters, four envelopes, six LFOs, eight macros and a modulation matrix
    of 64 slots. Every part of it, the matrix included, is an ordinary parameter. */
class WavetableDevice : public Processor
{
public:
    static std::unique_ptr<Processor> create();

    /** Plays a table of the user's instead of the chosen built-in one. Null goes back. Safe while
        audio runs, from one thread at a time other than the audio thread. */
    virtual void setUserTable (int oscillator, std::shared_ptr<const Wavetable>) = 0;
};
}
