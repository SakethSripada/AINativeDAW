#pragma once

#include "ui/support/TimeAxis.h"
#include <vector>

namespace daw::ui
{
/** The grid that edits stick to. A grid of 0 means no snapping. */
namespace snap
{
inline Ticks down (Ticks t, Ticks grid)
{
    if (grid <= 0) return t;
    const Ticks rest = ((t % grid) + grid) % grid;
    return t - rest;
}

inline Ticks nearest (Ticks t, Ticks grid)      { return grid <= 0 ? t : down (t + grid / 2, grid); }
inline Ticks up (Ticks t, Ticks grid)           { return grid <= 0 ? t : down (t + grid - 1, grid); }
}

/** The chosen grid is a distance, 0 for none, or this: the finest that can be aimed at. */
inline constexpr Ticks adaptiveGrid = -1;

/** The distance that a chosen grid stands for at this zoom. The steps of an adaptive one are at
    least 12 pixels wide and no finer than `finest`. */
inline Ticks gridAt (Ticks chosen, const TimeAxis& axis, Ticks bar, Ticks finest)
{
    if (chosen != adaptiveGrid) return chosen;
    constexpr double narrowest = 12.0;
    for (Ticks step = finest; step < bar; step *= 2)
        if (axis.pixels (step) >= narrowest && bar % step == 0) return step;

    Ticks step = bar;
    while (axis.pixels (step) < narrowest) step *= 2;
    return step;
}

/** The next grid from one, for the keys that make it finer or coarser. */
inline Ticks steppedGrid (Ticks now, bool isFiner, Ticks coarsest)
{
    return std::clamp<Ticks> (isFiner ? now / 2 : std::max<Ticks> (1, now * 2), notation::ticksPerBeat / 8, coarsest);
}

/** The grids offered in menus. The value is the menu id: ticks, with the others replaced. */
struct GridChoice { Ticks ticks; const char* name; };
inline constexpr int snapOffId = 1, adaptiveId = 2;
inline int gridId (Ticks grid)                  { return grid == 0 ? snapOffId : grid == adaptiveGrid ? adaptiveId : (int) grid; }
inline Ticks gridOf (int id)                    { return id == snapOffId ? 0 : id == adaptiveId ? adaptiveGrid : id; }

/** Notes can be placed on any of these; clips only from a beat up. */
inline std::vector<GridChoice> gridChoices (Ticks bar)
{
    using notation::ticksPerBeat;
    return { { bar * 4, "4 bars" }, { bar, "1 bar" }, { ticksPerBeat * 2, "1/2" }, { ticksPerBeat, "1/4" }, { ticksPerBeat / 2, "1/8" },
             { ticksPerBeat / 3, "1/8T" }, { ticksPerBeat / 4, "1/16" }, { ticksPerBeat / 6, "1/16T" }, { ticksPerBeat / 8, "1/32" } };
}

/** Distances between grid lines worth drawing: none closer than this many pixels. */
inline Ticks visibleGrid (Ticks wanted, const TimeAxis& axis, Ticks bar, double closest = 7.0)
{
    Ticks step = wanted <= 0 ? notation::ticksPerBeat / 4 : wanted;

    while (axis.pixels (step) < closest)
        step = step < notation::ticksPerBeat ? notation::ticksPerBeat : step < bar ? bar : step * (step == bar ? 4 : 2);

    return step;
}
}
