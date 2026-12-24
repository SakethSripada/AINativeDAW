#pragma once

#include "notation/Notes.h"

namespace daw::notation
{
/** How playing departs from the grid: each step is a little late or early and louder or softer.
    Swing is a groove of two steps, of which the second is late.

    Notes are written on the grid and moved when they are played. What lies between two steps moves
    in proportion, so that a roll stays even and no two notes change places. */
struct Groove
{
    struct Step
    {
        double late = 0;                // in steps, from -0.5 to 0.5
        int loudness = 100;             // percent of the written velocity

        bool operator== (const Step&) const = default;
    };

    Ticks length = ticksPerBeat / 4;    // of a step
    std::vector<Step> steps;            // from the start of the pattern, over and over; none is straight
    int restart = 0;                    // the steps after which they start again; 0 is when they are through

    bool isStraight() const;

    /** Where a time is played, in ticks. Whole ticks would be too coarse for a sound's exact start. */
    double played (Ticks) const;

    /** The other way round: the tick that is played nearest to a time. */
    Ticks written (double time) const;
    int velocity (Ticks, int written) const;

    /** The same for a pattern with bars of this length: the first step always falls on a bar line, where
        it would drift in a bar of seven eighths or when the groove is from a longer bar. */
    Groove inBars (Ticks bar) const;

    /** Less or more of the same: 0 is straight, 1 leaves it. */
    Groove scaled (double amount) const;

    bool operator== (const Groove&) const = default;

private:
    const Step& stepAt (Ticks index) const;
};

/** An amount of 1 delays every second step by half a step, 2/3 plays triplets. */
Groove swing (double amount, Ticks step);

/** What a player did with sixteenths, averaged over the bars of a pattern. Steps without a note are straight. */
Groove takeGroove (const std::vector<Note>&, Ticks ticksPerBar);

/** One number for each sixteenth: how late it is in percent of a step, and after a slash its
    loudness, as in "0 12/80 -4 12/80". */
Result<Groove> parseGroove (std::string_view);
std::string printGroove (const Groove&);
}
