#pragma once

#include "ui/support/TimeAxis.h"
#include <juce_core/juce_core.h>
#include <optional>
#include <vector>

namespace daw::ui
{
/** Notes have no names of their own, so a selected one is known by where it is. */
struct NoteKey
{
    int channel = 0;
    Ticks start = 0;
    int pitch = 0;

    auto operator<=> (const NoteKey&) const = default;
};

struct TimeRange
{
    Ticks start = 0, end = 0;
    bool operator== (const TimeRange&) const = default;
};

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

    int track() const                               { return currentTrack; }
    int pattern() const                             { return currentPattern; }
    const std::vector<int>& clips() const           { return clipList; }        // sorted
    const std::vector<NoteKey>& notes() const       { return noteList; }        // sorted
    std::optional<TimeRange> range() const          { return timeRange; }

    bool hasClip (int number) const;
    bool hasNote (const NoteKey&) const;

    void setTrack (int);
    void setPattern (int);

    /** Selects one clip, or adds and removes it. It makes its track and pattern current. */
    void selectClip (int clip, int track, int pattern);
    void toggleClip (int clip, int track, int pattern);
    void setClips (std::vector<int>);

    void setNotes (std::vector<NoteKey>);
    void toggleNote (const NoteKey&);
    void setRange (std::optional<TimeRange>);
    void clear();                                   // clips, notes and range

    /** Forgets what no longer exists, after an edit or undo. */
    template <class TrackExists, class PatternExists, class ClipExists>
    void prune (TrackExists&& trackExists, PatternExists&& patternExists, ClipExists&& clipExists)
    {
        auto next = state();
        if (! trackExists (next.track)) next.track = 0;
        if (! patternExists (next.pattern)) next.pattern = 0;
        std::erase_if (next.clips, [&] (int c) { return ! clipExists (c); });
        apply (std::move (next));
    }

private:
    struct State
    {
        int track = 0, pattern = 0;
        std::vector<int> clips;
        std::vector<NoteKey> notes;
        std::optional<TimeRange> range;

        bool operator== (const State&) const = default;
    };

    int currentTrack = 0, currentPattern = 0;
    std::vector<int> clipList;
    std::vector<NoteKey> noteList;
    std::optional<TimeRange> timeRange;
    juce::ListenerList<Listener> listeners;

    State state() const                             { return { currentTrack, currentPattern, clipList, noteList, timeRange }; }
    void apply (State);
};
}
