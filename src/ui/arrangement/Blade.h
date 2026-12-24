#pragma once

#include "ui/support/TimeAxis.h"
#include "notation/BarMap.h"
#include <algorithm>
#include <cstdlib>
#include <optional>

/** Where the slice tool cuts. The line that is shown and the cut that follows both come from here. */
namespace daw::ui::blade
{
/** No piece of a clip is made shorter than this. */
inline constexpr Ticks shortest = notation::ticksPerBeat / 32;

/** The place in a clip where a cut at the pointer goes: the closest grid line, and if that is the
    clip's own edge or outside, the closest one inside. Without any it is the pointer's own place.
    Nothing if the clip is too short to be cut. */
inline std::optional<Ticks> placeIn (Ticks start, Ticks end, Ticks pointer, Ticks grid, const notation::BarMap& bars)
{
    const Ticks first = start + shortest, last = end - shortest;
    if (first > last) return {};
    if (grid <= 0) return std::clamp (pointer, first, last);

    const auto isInside = [&] (Ticks t) { return t >= first && t <= last; };
    const Ticks line = bars.snap (std::max<Ticks> (0, pointer), grid);
    if (isInside (line)) return line;

    // The outermost lines of the clip.
    Ticks after = bars.snapUp (first, grid), before = bars.snapDown (last, grid);
    if (isInside (after) && isInside (before)) return std::abs (after - pointer) <= std::abs (before - pointer) ? after : before;
    return std::clamp (pointer, first, last);
}
}
