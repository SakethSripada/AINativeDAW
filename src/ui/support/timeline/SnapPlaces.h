#pragma once

#include "ui/support/Snap.h"

namespace daw::ui
{
/** Collects the times that a drag sticks to besides the grid: the edges of other clips, sections,
    the playhead and the ends of the loop. */
class SnapPlaces
{
public:
    void add (Ticks t)                          { list.push_back (t); }
    void clear()                                { list.clear(); }

    /** The one within reach of the pointer that is closest to a time. */
    std::optional<Ticks> near (Ticks t, const TimeAxis& axis) const
    {
        std::optional<Ticks> best;
        auto least = (Ticks) (reach * axis.ticksPerPixel) + 1;
        for (auto p : list)
            if (const auto distance = std::abs (p - t); distance < least) { least = distance; best = p; }
        return best;
    }

    static constexpr double reach = 6.0;        // pixels

private:
    std::vector<Ticks> list;
};
}
