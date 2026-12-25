#pragma once

#include "ui/support/Motion.h"
#include "ui/support/Scene.h"
#include "ui/support/Snap.h"
#include <juce_graphics/juce_graphics.h>
#include <algorithm>
#include <map>
#include <optional>
#include <set>
#include <vector>

namespace daw::ui
{
/** How the arrangement is looked at. Not part of the project, so it isn't undone. */
struct ArrangementState
{
    TimeAxis axis;
    double scrollY = 0.0;
    Ticks grid = adaptiveGrid;
    bool cutsBelow = true;              // what a clip that is put over others by hand does to them
    bool movesAutomation = true;        // whether automation goes along with clips
    std::map<int, bool> folded;         // whether a group hides its tracks, where that was chosen by hand
    std::map<int, int> heights;         // only of tracks that differ from the default

    /** Channels that show their automation: the values that were asked for, with a curve or without
        one yet, then every other curve they have. The master has a row only while it is one of them. */
    std::map<int, std::vector<AutomationKey>> openLanes;

    /** What was copied from a lane: a stretch of this value, wherever it is pasted. */
    struct CopiedCurve { AutomationKey key; TimeRange range; };
    std::optional<CopiedCurve> copiedCurve;

    /** Keeps a lane open that has nothing in it. */
    void keepLane (int channel, const AutomationKey& key)
    {
        auto& asked = openLanes[channel];
        if (std::find (asked.begin(), asked.end(), key) == asked.end()) asked.push_back (key);
    }

    /** For the commands that put clips somewhere. */
    std::string over() const                       { return cutsBelow ? "cut" : "fade"; }

    int top() const                                 { return (int) std::lround (scrollY); }     // drawn on whole pixels
    Ticks step (Ticks bar) const                    { return gridAt (grid, axis, bar, notation::ticksPerBeat / 4); }

    static constexpr int trackHeight = 56, groupHeight = 80, masterHeight = 28, laneHeight = 80, smallest = 28, largest = 200;
    static constexpr double finest = 4.0, coarsest = 60000.0;       // ticks per pixel
};

/** How much of a track is left to see that can't be heard, because it is muted or others are soloed. */
inline constexpr float unheard = 0.45f;

/** Where every row and clip of the arrangement is, and what is under a point.
    Works without a window, so it can be tested. */
class ArrangementLayout
{
public:
    struct Row
    {
        int track = 0, y = 0, height = 0;
        bool isGroup = false;
        int strip = 0;                                  // the part at the bottom for the clips of hidden tracks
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
        float slot = 0.0f, slots = 1.0f;                // its share of the row, for summaries and for clips that overlap
        int colorOf = 0;                                // the track whose color it has
        bool isAudio = false, isLinked = false;         // others play the same notes
        Ticks fadeIn = 0, fadeOut = 0;                  // of audio
        daw::takes::Choice take;
        daw::takes::Window takesIn;
        int edition = 0;                                // of what is drawn in it
        int fadesFrom = 0;                              // the clip before it that is crossfaded into it, and lies in the same share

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

    /** If the rows themselves changed, those that were there go to their new places in a few frames, and
        everything below says where they are now. Their heights change at once. */
    void update (const Scene&, const ArrangementState&);

    /** Moves the rows on. Whether they are somewhere else than before. */
    bool step (double seconds);
    /** Whether a group hides its tracks. One of drums does by itself while all that they play is in the
        clips of the group, where every hit can be seen. */
    bool isFolded (int group) const                                 { return foldedGroups.count (group) > 0; }

    bool isMoving() const                                           { return ! glides.empty() || ! lifted.empty(); }
    bool isGliding (int track) const                                { return glides.count (track) > 0; }

    /** Holds these rows, one below the other, at a height of the content, over all others. Without any,
        those that were held go back to where they belong. */
    void lift (std::vector<int> tracks, int top);
    bool isLifted (int track) const                                 { return std::find (lifted.begin(), lifted.end(), track) != lifted.end(); }

    /** The rows where they belong. */
    const std::vector<Row>& settledRows() const                     { return settled; }

    const std::vector<Row>& rows() const                            { return rowList; }
    const std::vector<Block>& blocks (std::size_t row) const        { return blockLists[row]; }
    const std::vector<std::vector<Block>>& allBlocks() const        { return blockLists; }
    int totalHeight() const                                         { return settled.empty() ? 0 : settled.back().end(); }

    /** Heights here are of the content; add the scroll position to a view's own. */
    const Row* rowAt (int y) const;
    const Row* rowOrLanesAt (int y) const;                          // the row, also from a lane below it
    const Lane* laneAt (int y) const;
    const std::vector<Lane>& lanes() const                          { return laneList; }
    const Row* rowOf (int track) const;
    const Row* rowShowing (int track) const;                        // its own, or that of the group it is hidden in
    std::size_t indexOf (const Row& r) const                        { return (std::size_t) (&r - rowList.data()); }

    /** The small clips on the row of a folded group are only found if they are wanted. */
    Hit hitTest (juce::Point<int>, const TimeAxis&, bool withSummaries = false) const;

    /** The top and bottom of a clip on its row, in the content. */
    static std::pair<int, int> heightsOf (const Row&, const Block&);

    /** Where a clip's fades are dragged from. They follow the ends of the fades. */
    /** The clip that is crossfaded into this one. */
    static const Block* fadedInto (const std::vector<Block>&, const Block&);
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
    std::vector<Row> rowList, settled;                  // as they are shown, and where they belong
    std::map<int, motion::Glide> glides;                // the heights of rows on their way
    std::vector<int> lifted;
    std::set<int> foldedGroups;
    std::set<int> playing;                              // tracks and groups with clips of their own, if there are groups
    std::map<int, int> foldedInto;                      // a hidden track and the group whose row stands for it
    int liftedTop = 0;
    std::vector<std::vector<Block>> blockLists;         // by start
    std::map<int, std::size_t> rowPlaces;
    std::vector<Lane> laneList;

    void place();
    void fold (const Scene&, const ArrangementState&);
    void placeSummaries();
    static int layer (std::vector<Block*>&);
    static bool areCrossfaded (const Block&, const Block& next);
    void addRow (const Scene&, const ArrangementState&, int channel, int height, bool isGroup);
};
}
