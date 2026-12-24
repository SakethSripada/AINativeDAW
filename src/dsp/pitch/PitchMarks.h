#pragma once

#include "dsp/pitch/PitchHistory.h"

namespace daw::dsp
{
/** Places one mark in each period of a sung note, always at the same spot of the wave: where its
    energy is centered. Grains cut around the marks can be laid down closer together or further
    apart, which changes the pitch and keeps the vowel. */
class PitchMarks
{
public:
    struct Mark
    {
        double time = 0;                                // in samples
        std::int64_t run = 0;                           // counts the stretches between two rests
        bool isFirst = false;                           // of its run
    };

    void reset();

    /** Call after each reading was added to the history. */
    void update (const VoicePitchTracker&, const PitchHistory&);

    std::int64_t end() const                            { return count; }
    std::int64_t begin() const                          { return std::max<std::int64_t> (0, count - (std::int64_t) marks.size()); }
    const Mark& operator[] (std::int64_t i) const       { return marks[(std::size_t) i % marks.size()]; }

    /** True when no more marks will follow in this run. */
    bool isOver (std::int64_t run) const                { return run < currentRun || ! isSinging; }

private:
    void add (double time, bool isFirst);

    std::array<Mark, 256> marks;
    std::int64_t count = 0, currentRun = 0;
    bool isSinging = false;
};
}
