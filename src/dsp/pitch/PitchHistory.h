#pragma once

#include "dsp/pitch/VoicePitchTracker.h"
#include <array>
#include <cmath>

namespace daw::dsp
{
/** The latest readings of a voice, to look up what its pitch was at any recent moment. */
class PitchHistory
{
public:
    struct Entry
    {
        double time = 0, octaves = 0;                   // octaves: log2 of the period in samples
        double shift = 0;                               // semitones by which the voice should move
        double note = 0;                                // the one it is drawn to
        bool isVoiced = false;
    };

    void clear()                                        { count = 0; }
    bool isEmpty() const                                { return count == 0; }
    const Entry& newest() const                         { return entries[(count - 1) & mask]; }

    void add (const PitchReading& r, double shift, double note = 0)
    {
        const Entry entry { r.time, r.period > 0 ? std::log2 (r.period) : 0.0, shift, note, r.isVoiced };

        // A note is noticed a little after it began, so its first pitch counts for the moments before too.
        if (r.isVoiced)
            for (std::size_t back = 1; back <= std::min<std::size_t> (4, count); ++back)
            {
                auto& earlier = entries[(count - back) & mask];
                if (earlier.isVoiced) break;
                earlier.octaves = entry.octaves;
                earlier.shift = shift;
                earlier.note = note;
            }

        entries[count++ & mask] = entry;
    }

    /** Between two readings of a sung pitch everything moves in a line. Before the oldest and after
        the newest, the nearest one counts. There must be one. */
    Entry at (double time) const
    {
        const std::size_t oldest = count > entries.size() ? count - entries.size() : 0;
        auto i = count - 1;
        while (i > oldest && entries[i & mask].time > time) --i;

        const auto& before = entries[i & mask];
        if (i + 1 == count || before.time >= time) return before;

        const auto& after = entries[(i + 1) & mask];
        const double x = (time - before.time) / (after.time - before.time);
        if (! before.isVoiced || ! after.isVoiced) return x < 0.5 ? before : after;
        return { time, std::lerp (before.octaves, after.octaves, x), std::lerp (before.shift, after.shift, x), x < 0.5 ? before.note : after.note, true };
    }

private:
    static constexpr std::size_t mask = 63;
    std::array<Entry, mask + 1> entries;
    std::size_t count = 0;
};
}
