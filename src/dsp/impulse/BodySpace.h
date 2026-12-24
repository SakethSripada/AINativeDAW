#pragma once

#include "dsp/impulse/Impulse.h"
#include "dsp/impulse/ResponseMath.h"

namespace daw::dsp
{
/** A small loudspeaker or another box that colors what goes through it. */
struct SpeakerBody
{
    /** Adds up to the gain in decibels at a frequency: where it begins and ends, and how it rings. */
    struct Ring { double hz, db, octaves; };

    std::vector<response::CurvePoint> curve;
    std::vector<Ring> rings;
    double boxSeconds = 0.012;                          // of the reflections in and around it, to fall by 60 dB
    double boxLevel = 0.25;                             // their share of the sound
};

ImpulsePtr makeSpeaker (const SpeakerBody&, unsigned seed);

/** Things that ring at certain pitches, one after the other or all at once. */
struct RingingBody
{
    struct Mode { double hz, db, seconds; };            // seconds to fall by 60 dB

    std::vector<Mode> modes;
    double riseSeconds = 0.002;
    double wash = 0;                                    // share of noise around the modes
};

ImpulsePtr makeRinging (const RingingBody&, unsigned seed);

/** Noise with a shape of its own: clouds, bursts and drops. */
struct NoiseCloud
{
    double seconds = 4;                                 // of the whole response
    std::function<double (int octave, double seconds)> power;
    response::GainDb filter {};                         // over all of it, in dB
    double grainsPerSecond = 0;                         // 0 is dense noise
};

ImpulsePtr makeCloud (const NoiseCloud&, unsigned seed);
}
