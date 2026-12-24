#pragma once

#include "dsp/delay/LaneBlock.h"

namespace daw::dsp
{
/** The loops that most of a reverb's time goes into, compiled once for every machine and once for those with
    AVX2. They work in runs of eight samples: the rest of the last run in a lane is room to spare. */
struct LaneKernels
{
    /** Mixes every lane with every other by rotating pairs of them through the same angle. At 45 degrees
        each lane ends up as an equal mix of all 16. The energy stays the same once the result is multiplied
        by the fourth power of the angle's cosine, which is left to the caller because lanes usually have a
        gain to apply anyway. */
    void (*rotate) (LaneBlock&, int count, float tangent);

    /** Goes from one source to another: weight + weightStep * n is the share of the second. */
    void (*crossfade) (float* destination, const float* from, const float* to, float gain, float weight, float weightStep, int count);

    /** Reads between the samples of a delay line, each value from a place of its own. */
    void (*interpolate) (float* destination, const SincDelayLine::Place*, int count);

    static LaneKernels baseline();
    static LaneKernels fastest();
};
}
