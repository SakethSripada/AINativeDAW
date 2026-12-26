#pragma once

#include "ui/support/Scene.h"
#include "ui/support/timeline/ViewMotion.h"
#include <juce_graphics/juce_graphics.h>

namespace daw::ui
{
/** Where steps are across a row: small gaps between them, larger ones at beats and bars. */
struct StepLayout
{
    static constexpr int usualRow = 40, lowRow = 32, highRow = 60, gap = 2, extraGap = 4, inset = 14;
    static constexpr int usualWidth = 24, narrowWidth = 14, widest = 96, widestZoomed = 120;

    Ticks step = notation::ticksPerBeat / 4, length = 0, bar = 4 * notation::ticksPerBeat;
    int cellWidth = usualWidth, rowHeight = usualRow;
    Ticks beat = notation::ticksPerBeat;

    int cellHeight() const              { return rowHeight - 8; }
    int count() const                   { return (int) ((length + step - 1) / step); }

    /** Counted from the start of the pattern. The last one of a bar can be short, as in 7/8. */
    int beatOf (int index) const        { return (int) (index * step / bar * ((bar + beat - 1) / beat) + index * step % bar / beat); }

    int xOf (int index) const
    {
        return inset + index * (cellWidth + gap) + (beatOf (index) + (int) (index * step / bar)) * extraGap;
    }

    int totalWidth() const              { return xOf (juce::jmax (0, count() - 1)) + cellWidth + inset; }

    /** The step under a pixel; the gap after a step belongs to it. -1 outside the pattern. */
    int indexAt (int x) const
    {
        if (x < inset) return -1;

        // No gap makes a step narrower than its cell, so the guess is never too low.
        int index = juce::jmin (count() - 1, (x - inset) / (cellWidth + gap));
        while (index > 0 && xOf (index) > x) --index;
        return x < xOf (index) + cellWidth + gap + (index + 1 < count() ? extraGap * 2 : 0) ? index : -1;
    }

    /** For notes that aren't steps: time within a cell is even, and the gaps take none. */
    double xOfTime (Ticks t) const
    {
        const auto index = (int) (t / step);
        return xOf (index) + (double) (t % step) / (double) step * cellWidth;
    }

    /** The other way around, for any pixel from the first step on. */
    double timeAt (double x) const
    {
        int index = std::clamp ((int) ((x - inset) / (cellWidth + gap)), 0, std::max (0, count() - 1));
        while (index > 0 && xOf (index) > x) --index;
        return ((double) index + std::clamp ((x - xOf (index)) / cellWidth, 0.0, 1.0)) * (double) step;
    }

    /** Fills the width with steps, within what is comfortable to hit and to read. */
    void fitTo (int width)
    {
        cellWidth = 0;
        cellWidth = juce::jlimit (narrowWidth, widest, (width - totalWidth()) / juce::jmax (1, count()));
    }
};

/** Steps have whole pixels at every zoom, and gaps that don't grow with them. */
class StepShape final : public TimeShape
{
public:
    explicit StepShape (const StepLayout& l) : layout (l) {}

    int cellWidth (double ticksPerPixel) const      { return std::clamp ((int) std::lround ((double) layout.step / ticksPerPixel), StepLayout::narrowWidth, StepLayout::widestZoomed); }
    double pixelOf (double tick, double ticksPerPixel) const override
    {
        const auto l = zoomed (ticksPerPixel);
        const int index = std::clamp ((int) (tick / (double) l.step), 0, std::max (0, l.count() - 1));
        return l.xOf (index) + (tick / (double) l.step - index) * l.cellWidth;
    }
    double tickAt (double pixel, double ticksPerPixel) const override       { return zoomed (ticksPerPixel).timeAt (pixel); }

private:
    const StepLayout& layout;

    StepLayout zoomed (double ticksPerPixel) const  { auto l = layout; l.cellWidth = cellWidth (ticksPerPixel); return l; }
};
}
