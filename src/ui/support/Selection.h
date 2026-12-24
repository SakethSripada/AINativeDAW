#pragma once

#include "ui/support/TimeAxis.h"
#include <functional>
#include <juce_core/juce_core.h>
#include <optional>
#include <vector>

namespace daw::ui
{
/** Notes have no names of their own, so a selected one is known by where it is. The pattern belongs
    to that: two editors may show the same track, with notes at the same place in each. */
struct NoteKey
{
    int pattern = 0, channel = 0;
    Ticks start = 0;
    int pitch = 0;

    auto operator<=> (const NoteKey&) const = default;
};

struct TimeRange
{
    Ticks start = 0, end = 0;
    bool operator== (const TimeRange&) const = default;
};

/** Stands for the master where a track is current. Tracks count from 1. */
inline constexpr int masterChannel = -1;

/** The number that a clip and its pattern have while only the editors know them. */
inline constexpr int newNumber = -1;

/** What is selected, shared by every view: selecting something anywhere selects it everywhere.

    Clips and notes are alternatives. The current track and pattern are what the editors
    show, and stay when the selection is cleared. */
class Selection
{
public:
    struct Listener
    {
        virtual ~Listener() = default;
        virtual void selectionChanged() = 0;
    };

    void addListener (Listener* l)                  { listeners.add (l); }
    void removeListener (Listener* l)               { listeners.remove (l); }

    int track() const                               { return currentTrack; }    // 0 for none, or masterChannel
    int device() const                              { return currentDevice; }   // 0 for none
    const std::vector<int>& tracks() const          { return trackSet; }        // the current track and others chosen with it, sorted
    bool hasTrack (int number) const;
    int pattern() const                             { return currentPattern; }
    const std::vector<int>& clips() const           { return clipList; }        // sorted
    const std::vector<NoteKey>& notes() const       { return noteList; }        // sorted
    std::optional<TimeRange> range() const          { return timeRange; }

    bool hasClip (int number) const;
    bool hasNote (const NoteKey&) const;
    std::vector<NoteKey> notesIn (int pattern, int channel) const;      // what an editor of this lane may touch

    void setTrack (int);                            // and only this one
    void toggleTrack (int);                         // adds or removes it; one stays current
    void setTracks (std::vector<int>, int current);
    void setDevice (int);
    void setPattern (int);

    /** Selects one clip, or adds and removes it. It makes its track and pattern current. */
    void selectClip (int clip, int track, int pattern);
    void toggleClip (int clip, int track, int pattern);
    void setClips (std::vector<int>);

    void setNotes (std::vector<NoteKey>);
    void toggleNote (const NoteKey&);
    void setRange (std::optional<TimeRange>);
    void clear();                                   // clips, notes and range

    /** Says which pattern the editors show, whenever another track or clips are about to be selected or a
        pattern is asked for. It hears of that before any listener, so that all of them see both together. */
    std::function<int (int track, const std::vector<int>& clips, int pattern)> patternFor;

    /** Forgets what no longer exists, after an edit or undo. The pattern is the one that the editors show now;
        if it was new before, its notes stay selected. */
    template <class TrackExists, class ClipExists, class DeviceExists>
    void prune (int pattern, TrackExists&& trackExists, ClipExists&& clipExists, DeviceExists&& deviceExists)
    {
        auto next = state();
        std::erase_if (next.tracks, [&] (int t) { return ! trackExists (t); });
        if (! trackExists (next.track)) next.track = next.tracks.empty() ? 0 : next.tracks.front();
        if (! deviceExists (next.device)) next.device = 0;
        if (next.pattern == newNumber) for (auto& key : next.notes) key.pattern = pattern;
        else if (next.pattern != pattern) next.notes.clear();
        next.pattern = pattern;
        std::erase_if (next.clips, [&] (int c) { return ! clipExists (c); });
        apply (std::move (next));
    }

private:
    struct State
    {
        int track = 0, pattern = 0, device = 0;
        std::vector<int> tracks;
        std::vector<int> clips;
        std::vector<NoteKey> notes;
        std::optional<TimeRange> range;

        bool operator== (const State&) const = default;
    };

    int currentTrack = 0, currentPattern = 0, currentDevice = 0;
    std::vector<int> trackSet;
    std::vector<int> clipList;
    std::vector<NoteKey> noteList;
    std::optional<TimeRange> timeRange;
    juce::ListenerList<Listener> listeners;

    State state() const                             { return { currentTrack, currentPattern, currentDevice, trackSet, clipList, noteList, timeRange }; }
    void apply (State);
};
}
