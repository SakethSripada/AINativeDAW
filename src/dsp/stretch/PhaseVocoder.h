#pragma once

#include "dsp/spectral/Fft.h"
#include "dsp/stretch/Recording.h"
#include "dsp/stretch/TimeMap.h"
#include <vector>

namespace daw::dsp
{
/** Stretches sound of any kind by overlapping short pieces of it whose waves are turned so that each goes
    on where the one before left off. Waves close to a strong one turn along with it, which keeps their shape
    (Laroche and Dolson, "Improved Phase Vocoder Time-Scale Modification of Audio", 1999). Where the map has
    the speed of the recording, the result is the recording to the bit of rounding.

    For background threads. */
class PhaseVocoder
{
public:
    /** The size is a power of two; the map counts frames. Both references must outlive it. Its first frame of
        output is `start`. */
    PhaseVocoder (Recording&, const TimeMap&, int size, std::int64_t start = 0);

    /** The next frames of output, one block after another. */
    void read (int count, float* const* destination);

private:
    Recording& source;
    const TimeMap& map;
    const int size, hop, channels;
    Fft fft { size };
    std::vector<float> window;

    std::int64_t nextFrame;                             // of output, where the next piece begins
    std::int64_t position;                              // of output, read so far
    bool isFirst = true;
    std::vector<float> sum[Recording::maxChannels];     // from position on
    std::vector<AlignedVector> now, before, last;       // spectra by channel; last is what was written
    AlignedVector time;
    std::vector<float> read1, read2, power;
    std::vector<int> peaks;

    void transform (std::int64_t start, std::vector<AlignedVector>& spectra);
    void turn();
    void add();
};
}
