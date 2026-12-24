#pragma once

#include "ui/support/Scene.h"
#include "ui/support/Snap.h"
#include <juce_graphics/juce_graphics.h>
#include <map>
#include <set>

namespace daw::ui
{
/** How the arrangement is looked at. Not part of the project, so it isn't undone. */
struct ArrangementState
{
    TimeAxis axis;
    double scrollY = 0.0;
    Ticks grid = adaptiveGrid;
    std::set<int> folded;               // groups that hide their tracks
    std::map<int, int> heights;         // only of tracks that differ from the default

    /** Channels that show their automation: every curve they have, then the values that were
        asked for and have none yet. The master has a row only while it is one of them. */
    std::map<int, std::vector<AutomationKey>> openLanes;

    /** Keeps a lane open that has nothing in it. */
    void keepLane (int channel, const AutomationKey& key)
    {
        auto& asked = openLanes[channel];
        if (std::find (asked.begin(), asked.end(), key) == asked.end()) asked.push_back (key);
    }

    int top() const                                 { return (int) std::lround (scrollY); }     // drawn on whole pixels
    Ticks step (Ticks bar) const                    { return gridAt (grid, axis, bar, notation::ticksPerBeat / 4); }

    static constexpr int trackHeight = 46, groupHeight = 80, masterHeight = 28, laneHeight = 40, smallest = 24, largest = 200;
    static constexpr double finest = 4.0, coarsest = 60000.0;       // ticks per pixel
};

/** Where every row and clip of the arrangement is, and what is under a point.
    Works without a window, so it can be tested. */
class ArrangementLayout
{
public:
    struct Row
    {
        int track = 0, y = 0, height = 0;
        bool isGroup = false;
        int lanesHeight = 0;                            // of the automation below it

        int bottom() const      { return y + height; }
        int end() const         { return bottom() + lanesHeight; }
        bool operator== (const Row&) const = default;
    };

    /** The automation of one value. */
    struct Lane
    {
        int channel = 0, y = 0;
        AutomationKey key;

        int bottom() const      { return y + ArrangementState::laneHeight; }
    };

    /** A clip as drawn on one row. */
    struct Block
    {
        enum class Type
        {
            whole,          // on the row of the track or group that owns the pattern
            lane,           // one track's part of a group's pattern, on that track's row
            summary         // a clip inside a folded group, shown small on the group's row
        };

        Type type = Type::whole;
        int clip = 0, pattern = 0, channel = 0;         // channel 0 shows every lane
        Ticks start = 0, end = 0, offset = 0;
        bool mute = false;
        float slot = 0.0f, slots = 1.0f;                // of a summary: its share of the row
        int colorOf = 0;                                // the track whose color it has
        bool isAudio = false;
        Ticks fadeIn = 0, fadeOut = 0;                  // of audio
        daw::takes::Choice take;
        daw::takes::Window takesIn;
        int edition = 0;                                // of what is drawn in it

        auto operator<=> (const Block&) const = default;
    };

    /** The fades and the gain are in the top of audio clips, the takes in that of clips with several. */
    enum class Zone { body, start, end, fadeIn, fadeOut, gain, previousTake, takes, nextTake };

    struct Hit
    {
        const Block* block = nullptr;
        Zone zone = Zone::body;
        explicit operator bool() const      { return block != nullptr; }
    };

    void update (const Scene&, const ArrangementState&);

    const std::vector<Row>& rows() const                            { return rowList; }
    const std::vector<Block>& blocks (std::size_t row) const        { return blockLists[row]; }
    const std::vector<std::vector<Block>>& allBlocks() const        { return blockLists; }
    int totalHeight() const                                         { return rowList.empty() ? 0 : rowList.back().end(); }

    /** Heights here are of the content; add the scroll position to a view's own. */
    const Row* rowAt (int y) const;
    const Row* rowOrLanesAt (int y) const;                          // the row, also from a lane below it
    const Lane* laneAt (int y) const;
    const std::vector<Lane>& lanes() const                          { return laneList; }
    const Row* rowOf (int track) const;
    std::size_t indexOf (const Row& r) const                        { return (std::size_t) (&r - rowList.data()); }

    Hit hitTest (juce::Point<int>, const TimeAxis&) const;

    /** Where a clip's fades are dragged from. They follow the ends of the fades. */
    static std::pair<double, double> fadeHandles (const Block&, const TimeAxis&);

    /** Where a clip says which of its takes plays, from left to right with an arrow at both ends.
        It stays at the end of the place that the takes share, also beside the clip while a short
        take plays. Nothing if there is only one take, or no room. */
    static constexpr double takeArrow = 14.0;
    static std::optional<std::pair<double, double>> takeControl (const Block&, const TimeAxis&);
    static bool isBesideClip (const Block&, const std::pair<double, double>& takeControl, const TimeAxis&);

    /** The clips that touch an area of the content. */
    std::vector<int> clipsIn (juce::Rectangle<int>, const TimeAxis&) const;

private:
    std::vector<Row> rowList;
    std::vector<std::vector<Block>> blockLists;         // by start
    std::map<int, std::size_t> rowPlaces;
    std::vector<Lane> laneList;

    void addRow (const Scene&, const ArrangementState&, int channel, int height, bool isGroup);
};
}
