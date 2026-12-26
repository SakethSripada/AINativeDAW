#pragma once

#include "notation/Time.h"
#include <vector>

namespace daw::notation
{
/** A time signature. A beat is always a quarter note, so a bar of 6/8 is three beats long. */
struct Meter
{
    int top = 4, bottom = 4;

    Ticks bar() const                                   { return ticksPerBeat * 4 * top / bottom; }

    /** What the lower number counts: an eighth note in 6/8. */
    Ticks count() const                                 { return ticksPerBeat * 4 / bottom; }

    /** What the foot taps: three eighths in 6/8, 9/8 and 12/8, and a quarter note in the others. */
    Ticks beat() const                                  { return bottom >= 8 && top > 3 && top % 3 == 0 ? 3 * count() : ticksPerBeat; }

    std::string toString() const                        { return std::to_string (top) + "/" + std::to_string (bottom); }
    bool operator== (const Meter&) const = default;
};

/** Reads "4/4" or "6/8". */
Result<Meter> parseMeter (std::string_view);

/** Where the bars of a song are, when its meter changes on the way. */
class BarMap
{
public:
    struct Change
    {
        int bar = 1;                    // where it begins
        Meter meter;
        Ticks start = 0;                // worked out from the ones before

        bool operator== (const Change&) const = default;
    };

    /** By bar. Without a change at bar 1 the song starts in 4/4. */
    explicit BarMap (std::vector<Change> = {});

    const std::vector<Change>& changes() const          { return list; }

    /** The change that is in force at a time. */
    const Change& at (Ticks) const;

    int barAt (Ticks) const;
    Ticks startOf (int bar) const;

    /** The same place in a later bar. */
    Ticks addBars (Ticks t, int count) const            { const int bar = barAt (t); return startOf (bar + count) + t - startOf (bar); }

    Ticks toTicks (const Position& p) const             { return startOf (p.bar) + p.beat - ticksPerBeat; }
    Position toPosition (Ticks) const;

    /** The grid line at or before a time. A grid of whole bars, as they are at the start of the
        song, follows the bars; finer ones start again in each bar. A grid of 0 has a line everywhere. */
    Ticks snapDown (Ticks, Ticks grid) const;
    Ticks snapUp (Ticks, Ticks grid) const;
    Ticks snap (Ticks, Ticks grid) const;

    /** The next grid line after one. */
    Ticks next (Ticks line, Ticks grid) const;

private:
    std::vector<Change> list;
};
}
