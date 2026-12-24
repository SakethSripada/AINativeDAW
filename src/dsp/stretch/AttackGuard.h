#pragma once

#include "dsp/stretch/Recording.h"
#include "dsp/stretch/TimeMap.h"
#include <vector>

namespace daw::dsp
{
/** Stretching in long pieces spreads each attack over the time before it. There this holds the result down to
    the level that the recording has at that place. For background threads. */
class AttackGuard
{
public:
    /** `reach` is how far before an attack to look, in frames. The attacks are frames of the recording, in
        order. The recording and the map must outlive it. */
    AttackGuard (Recording&, const TimeMap&, const std::vector<double>& attacks, int reach);

    /** The next frames of the result, in place. */
    void process (float* const* audio, int count);

private:
    static constexpr int step = 64;                     // the level is compared this often

    Recording& source;
    const TimeMap& map;
    const int reach;
    std::vector<double> places;                         // attacks in the result
    std::size_t next = 0;
    std::int64_t position = 0;
    std::vector<float> history, original[Recording::maxChannels];       // energy of the last steps; the recording there
    float gain = 1;

    void processStep (float* const* audio, int count);
};
}
