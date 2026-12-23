#pragma once

#include "base/Result.h"
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

/** Musical time as text. All times are whole ticks, so nothing drifts through
    repeated reading and writing. */
namespace daw::notation
{
using Ticks = std::int64_t;
inline constexpr Ticks ticksPerBeat = 3840;

/** round (a * b / c) with halves rounded up, for non-negative results. */
constexpr Ticks scaled (Ticks a, Ticks b, Ticks c)     { return (2 * a * b + c) / (2 * c); }

constexpr double toBeats (Ticks t)                      { return (double) t / (double) ticksPerBeat; }

/** Rounds to the nearest tick. */
Ticks fromBeats (double beats);

/** Reads "2.5", "1/3", "2+1/3" or "3-20t" (20 ticks before 3). */
std::optional<Ticks> parseTicks (std::string_view);

/** The shortest exact text for a time. */
std::string printTicks (Ticks);

/** A place in the song, counted from bar 1 beat 1. */
struct Position
{
    int bar = 1;
    Ticks beat = ticksPerBeat;      // ticksPerBeat is beat 1

    auto operator<=> (const Position&) const = default;
};

/** Reads "5", "5.3" (bar 5, beat 3), "5.3.5" (beat 3.5) or "5.2+1/3". */
Result<Position> parsePosition (std::string_view);
std::string printPosition (const Position&);
}
