#pragma once

#include "notation/Time.h"
#include <algorithm>
#include <cmath>

namespace daw::ui
{
using notation::Ticks;

/** Maps song time to pixels across one view. */
struct TimeAxis
{
    double ticksPerPixel = 240.0;
    double origin = 0.0;                        // ticks at x = 0

    double toX (Ticks t) const                  { return ((double) t - origin) / ticksPerPixel; }

    /** The pixel where something at this time is drawn. Always rounded the same way, so that things
        keep their distances when the view scrolls by whole pixels. */
    int pixelAt (Ticks t) const                 { return (int) std::floor (toX (t) + 0.500001); }

    Ticks toTicks (double x) const              { return (Ticks) std::llround (origin + x * ticksPerPixel); }
    double pixels (Ticks length) const          { return (double) length / ticksPerPixel; }

    /** Changes the scale and keeps the time under this pixel where it is. */
    void zoomAround (double x, double factor, double finest, double coarsest)
    {
        const double fixed = origin + x * ticksPerPixel;
        ticksPerPixel = std::clamp (ticksPerPixel / factor, finest, coarsest);
        origin = std::max (0.0, fixed - x * ticksPerPixel);
    }

    void scrollBy (double pixelsRight)          { origin = std::max (0.0, origin + pixelsRight * ticksPerPixel); }

    void fit (Ticks start, Ticks end, double width, double finest, double coarsest)
    {
        ticksPerPixel = std::clamp ((double) (end - start) / std::max (1.0, width), finest, coarsest);
        origin = std::max (0.0, (double) start);
    }

    bool operator== (const TimeAxis&) const = default;
};
}
