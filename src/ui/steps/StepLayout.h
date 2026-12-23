#pragma once

#include "ui/support/Scene.h"
#include <juce_graphics/juce_graphics.h>

namespace daw::ui
{
/** Where steps are across a row: small gaps between them, larger ones at beats and bars. */
struct StepLayout
{
    static constexpr int rowHeight = 30, cellHeight = 22, gap = 2, extraGap = 4, inset = 14;
    static constexpr int usualWidth = 24, narrowWidth = 14, widest = 40;

    Ticks step = notation::ticksPerBeat / 4, length = 0, bar = 4 * notation::ticksPerBeat;
    int cellWidth = usualWidth;

    int count() const                   { return (int) ((length + step - 1) / step); }
    int beatOf (int index) const        { return (int) (index * step / notation::ticksPerBeat); }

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

    /** Fills the width with steps, within what is comfortable to hit and to read. */
    void fitTo (int width)
    {
        cellWidth = 0;
        cellWidth = juce::jlimit (narrowWidth, widest, (width - totalWidth()) / juce::jmax (1, count()));
    }
};
}
