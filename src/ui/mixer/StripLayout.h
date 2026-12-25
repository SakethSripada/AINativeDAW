#pragma once

#include "ui/controls/Fader.h"
#include "ui/controls/LevelScale.h"

namespace daw::ui
{
enum class StripWidth { narrow = 40, normal = 84, wide = 104 };

/** What strips show, the same for all of them: as many rows as the fullest one uses, and only the
    sections that the user wants to see. */
struct StripRows
{
    int slots = 0, sends = 0;           // in use
    bool hasInserts = true, hasSends = true, hasRouting = true;
    bool isPeakBelow = false;           // the level: narrow strips have no room for it beside

    bool operator== (const StripRows&) const = default;
};

/** Where the parts of a strip are. All strips and the labels beside them have the same height
    and so the same rows. Lists take the rows that are in use, below a plus that stays where it is, and
    everything else goes to the fader. When there is little room, parts go in the order of how much
    they are missed: the fader and mute stay to the end. */
struct StripLayout
{
    static constexpr int addHeight = 18, slotHeight = 20, slotStep = 21, sendHeight = 15, sendStep = 17, sectionGap = 5;
    static constexpr int lowestFader = 70, usualFader = 104;

    juce::Rectangle<int> plate, color, name, addSlot, slots, addSend, sends, pan, toggles, fader, level, peak, output;
    int visibleSlots = 0, visibleSends = 0;

    StripLayout (juce::Rectangle<int> area, StripWidth width, const StripRows& rows)
    {
        // Strips stand one pixel apart, and their texts start in line with the color mark.
        const bool isNarrow = width == StripWidth::narrow;
        const int side = isNarrow ? 3 : 4, textLeft = isNarrow ? 3 : 8;
        const auto text = [&] (juce::Rectangle<int> row) { return row.withTrimmedLeft (textLeft).withTrimmedRight (isNarrow ? 2 : 1); };
        area.removeFromRight (1);
        plate = area.withTrimmedTop (1).withTrimmedBottom (1);

        int spare = area.getHeight() - 4 - 22 - lowestFader;
        const auto take = [&] (int wanted) { const bool fits = spare >= wanted; if (fits) spare -= wanted; return fits; };

        const bool hasToggles = take (22), hasLevel = take (18), hasPan = take (28), hasPeakRow = rows.isPeakBelow && take (14);
        const bool showsInserts = rows.hasInserts && take (addHeight + sectionGap);
        if (showsInserts && rows.slots > 0 && take (slotStep)) visibleSlots = 1;
        int faderHeight = lowestFader + juce::jlimit (0, juce::jmax (0, spare), usualFader - lowestFader);
        spare -= faderHeight - lowestFader;
        const bool hasOutput = rows.hasRouting && take (19);
        const bool showsSends = rows.hasSends && take (addHeight + sectionGap);

        // In a low mixer the lists take most of what is left, in turns: the fader has its usual length by now.
        for (int left = spare * 4 / 5;;)
        {
            const auto grow = [&] (int& visible, int wanted, int step)
            {
                if (visible >= wanted || left < step) return false;
                ++visible;
                left -= step;
                spare -= step;
                return true;
            };

            const bool hasSend = showsSends && grow (visibleSends, rows.sends, sendStep);
            const bool hasSlot = showsInserts && grow (visibleSlots, rows.slots, slotStep);
            if (! hasSend && ! hasSlot) break;
        }

        faderHeight += juce::jmax (0, spare);

        color = area.removeFromTop (4).withTrimmedTop (3).withHeight (3).reduced (textLeft, 0);
        name = text (area.removeFromTop (22));
        const auto row = [&] (int height) { return area.removeFromTop (height).reduced (side, 0); };

        if (showsInserts)
        {
            addSlot = row (addHeight).withTrimmedBottom (2);
            slots = row (visibleSlots * slotStep);
            area.removeFromTop (sectionGap);
        }

        if (showsSends)
        {
            addSend = row (addHeight).withTrimmedBottom (2);
            sends = row (visibleSends * sendStep);
            area.removeFromTop (sectionGap);
        }

        if (hasPan)     pan = row (28);
        if (hasToggles) toggles = area.removeFromTop (22).withTrimmedBottom (4).reduced (side + 1, 0);
        fader = row (faderHeight);

        if (hasLevel)
        {
            level = text (area.removeFromTop (18).withTrimmedTop (3));
            if (! rows.isPeakBelow) peak = level.removeFromRight (level.getWidth() / 2).withTrimmedRight (3);
        }

        if (hasPeakRow) peak = text (area.removeFromTop (14));
        if (hasOutput)  output = text (area.removeFromTop (19));
    }

    /** For a strip without sends and pan, whose devices can have their place too, with this height left for
        what is beside the fader. Everything else stays in line with the others. */
    void giveSendsToSlots (int wanted, int heightBeside)
    {
        if (addSlot.isEmpty()) return;
        const int end = juce::jmin ((toggles.isEmpty() ? fader : toggles).getY(), fader.getBottom() - heightBeside) - sectionGap;
        visibleSlots = juce::jmax (visibleSlots, juce::jmin (wanted, (end - slots.getY()) / slotStep));
        slots.setHeight (visibleSlots * slotStep);
        addSend = sends = pan = {};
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

    /** The marks of the scale that have room for a number. */
    std::vector<int> marks() const
    {
        return fader.getHeight() < 150 ? std::vector { 6, 0, -6, -12, -24, -36 } : std::vector { 6, 3, 0, -3, -6, -9, -12, -18, -24, -30, -36, -48 };
    }

    juce::Rectangle<int> send (int row) const       { return sends.withHeight (sendHeight).translated (0, row * sendStep); }
    juce::Rectangle<int> slot (int row) const       { return slots.withHeight (slotHeight).translated (0, row * slotStep); }
};
}
