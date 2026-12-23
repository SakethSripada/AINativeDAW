#pragma once

#include "ui/controls/Fader.h"
#include "ui/controls/LevelScale.h"

namespace daw::ui
{
enum class StripWidth { narrow = 40, normal = 72, wide = 104 };

/** Where the parts of a strip are. All strips and the labels beside them have the same height
    and so the same rows. When there is little room, parts go in the order of how much they
    are missed: the fader and mute stay to the end. */
struct StripLayout
{
    static constexpr int slotHeight = 20, slotStep = 22, mostSlots = 5, sendHeight = 15, sendStep = 17, visibleSends = 3;

    juce::Rectangle<int> plate, colour, name, slots, sends, pan, toggles, fader, level, peak, output;
    int visibleSlots = 0;

    StripLayout (juce::Rectangle<int> area, StripWidth width)
    {
        // Strips stand one pixel apart, and their texts start in line with the colour mark.
        const bool isNarrow = width == StripWidth::narrow;
        const int side = isNarrow ? 3 : 4, textLeft = isNarrow ? 3 : 8;
        const auto text = [&] (juce::Rectangle<int> row) { return row.withTrimmedLeft (textLeft).withTrimmedRight (isNarrow ? 2 : 1); };
        area.removeFromRight (1);
        plate = area.withTrimmedTop (1).withTrimmedBottom (1);
        int spare = area.getHeight() - 4 - 22 - 70;
        const auto take = [&] (int wanted) { const bool fits = spare >= wanted; if (fits) spare -= wanted; return fits; };

        const bool hasToggles = take (22), hasLevel = take (18), hasPan = take (28), hasPeak = take (15);
        int faderHeight = 70;
        const auto growFader = [&] (int to) { const int by = juce::jlimit (0, juce::jmax (0, spare), to - faderHeight); faderHeight += by; spare -= by; };
        const auto addSlots = [&] (int to) { while (visibleSlots < to && take (visibleSlots == 0 ? slotStep + 6 : slotStep)) ++visibleSlots; };

        addSlots (2);
        growFader (110);
        const bool hasOutput = take (20);
        const bool hasSends = take (visibleSends * sendStep + 6);
        addSlots (3);
        growFader (150);
        addSlots (mostSlots);
        faderHeight += juce::jmax (0, spare);

        colour = area.removeFromTop (4).withTrimmedTop (3).withHeight (3).reduced (textLeft, 0);
        name = text (area.removeFromTop (22));
        if (visibleSlots > 0)
        {
            slots = area.removeFromTop (visibleSlots * slotStep).reduced (side, 0);
            area.removeFromTop (6);
        }
        if (hasSends)
        {
            sends = area.removeFromTop (visibleSends * sendStep).reduced (side, 0);
            area.removeFromTop (6);
        }
        if (hasPan) pan = area.removeFromTop (28).reduced (side, 0);
        if (hasToggles) toggles = area.removeFromTop (22).withTrimmedBottom (4).reduced (side + 1, 0);
        fader = area.removeFromTop (faderHeight).reduced (side, 0);
        if (hasLevel) level = text (area.removeFromTop (18).withTrimmedTop (3));
        if (hasPeak) peak = text (area.removeFromTop (15));
        if (hasOutput) output = text (area.removeFromTop (20));
    }

    /** Fader caps travel between the middles of their end positions, and scale and meter with them. */
    float yOf (double db) const
    {
        const auto travel = (float) (fader.getHeight() - Fader::capHeight);
        return (float) fader.getY() + (float) Fader::capHeight / 2.0f + (1.0f - (float) LevelScale::fractionOf (db)) * travel;
    }

    juce::Rectangle<int> meterTravel() const
    {
        const int top = juce::roundToInt (yOf (6.0));
        return fader.withTop (top).withBottom (juce::jmax (top + 1, juce::roundToInt (yOf (-60.0))));
    }

    juce::Rectangle<int> send (int row) const       { return sends.withHeight (sendHeight).translated (0, row * sendStep); }
    juce::Rectangle<int> slot (int row) const       { return slots.withHeight (slotHeight).translated (0, row * slotStep); }
};
}
