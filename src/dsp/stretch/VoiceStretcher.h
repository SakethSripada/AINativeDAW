#pragma once

#include "dsp/stretch/Recording.h"
#include "dsp/stretch/SpectralEnvelope.h"
#include "dsp/stretch/TimeMap.h"
#include <memory>

namespace daw::dsp
{
/** Stretches one voice, or one instrument that plays one note at a time. Pieces of the recording overlap where
    their waves fit onto each other, so a period is left out or repeated and its shape never changes (Verhelst
    and Roelands, "Overlap-Add Methods for Time-Scaling of Speech", 1993).

    For background threads. */
class VoiceStretcher
{
public:
    /** If the recording was made to run `faster` than it was sung, the formants go back to where they were. The
        map counts frames. Both references must outlive it. */
    VoiceStretcher (Recording&, const TimeMap&, double faster);

    void read (int count, float* const* destination);

private:
    Recording& source;
    const TimeMap& map;
    const int size, hop, channels, reach;
    const double faster;
    std::vector<float> window;                          // squared, two of them add up to 1
    std::unique_ptr<SpectralEnvelope> envelope;
    Fft fft { size };
    AlignedVector time, spectrum;
    std::vector<float> magnitudes, gains;

    std::int64_t nextFrame, position = 0, lastFrom = 0;
    bool isFirst = true;
    std::vector<float> sum[Recording::maxChannels], piece[Recording::maxChannels], wanted, offered, coarseWanted, coarseOffered;

    int bestShift (std::int64_t from);
    void moveFormants();
    void add();
    void readMono (std::int64_t from, int count, std::vector<float>&);
};
}
