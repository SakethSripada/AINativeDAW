#pragma once

#include "dsp/stretch/Recording.h"
#include <list>
#include <vector>

namespace daw::dsp
{
/** A recording at another speed, and so at another pitch, as if a tape ran faster. */
class PitchedRecording final : public Recording
{
public:
    /** Twice as fast for a factor of 2. The source must outlive it. */
    PitchedRecording (Recording& source, double factor);

    void read (std::int64_t start, int count, float* const* destination) override;

private:
    static constexpr int positions = 512;               // of the kernel between two samples
    static constexpr int blockSize = 8192, mostKept = 6;

    struct Block { std::int64_t number = 0; std::vector<float> audio[maxChannels]; };

    Recording& source;
    const double factor;
    int halfWidth = 0;                                  // samples of the source to each side
    std::vector<float> table, input[maxChannels];
    std::list<Block> blocks;                            // the last ones that were read, newest first, as pieces overlap

    void make (std::int64_t start, int count, float* const* destination);
};
}
