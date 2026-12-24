#include "Selection.h"

namespace daw::ui
{
namespace
{
template <class T>
void sortUnique (std::vector<T>& list)
{
    if (! std::is_sorted (list.begin(), list.end())) std::sort (list.begin(), list.end());
    list.erase (std::unique (list.begin(), list.end()), list.end());
}

/** Adds the item to a sorted list, or removes it. Returns whether it is there now. */
template <class T>
bool toggle (std::vector<T>& list, const T& item)
{
    const auto place = std::lower_bound (list.begin(), list.end(), item);

    if (place != list.end() && *place == item)
    {
        list.erase (place);
        return false;
    }

    list.insert (place, item);
    return true;
}
}

void Selection::apply (State next)
{
    if (next == state()) return;

    if (patternFor && (next.track != currentTrack || next.clips != clipList || next.pattern != currentPattern))
        if (const int shown = patternFor (next.track, next.clips, next.pattern); shown != next.pattern)
        {
            next.pattern = shown;
            next.notes.clear();
        }

    currentTrack = next.track;
    currentPattern = next.pattern;
    currentDevice = next.device;
    trackSet = std::move (next.tracks);
    clipList = std::move (next.clips);
    noteList = std::move (next.notes);
    timeRange = next.range;
    listeners.call ([] (Listener& l) { l.selectionChanged(); });
}

bool Selection::hasClip (int number) const          { return std::binary_search (clipList.begin(), clipList.end(), number); }
bool Selection::hasTrack (int number) const         { return std::binary_search (trackSet.begin(), trackSet.end(), number); }
bool Selection::hasNote (const NoteKey& key) const  { return std::binary_search (noteList.begin(), noteList.end(), key); }

std::vector<NoteKey> Selection::notesIn (int pattern, int channel) const
{
    std::vector<NoteKey> found;
    for (auto& key : noteList) if (key.pattern == pattern && key.channel == channel) found.push_back (key);
    return found;
}

void Selection::setTrack (int number)
{
    auto next = state();
    if (next.track != number) { next.notes.clear(); next.device = 0; }
    next.track = number;
    next.tracks = number != 0 ? std::vector { number } : std::vector<int>();
    apply (std::move (next));
}

void Selection::toggleTrack (int number)
{
    auto next = state();
    if (next.track == number && next.tracks.size() < 2) return;
    const bool isThere = toggle (next.tracks, number);
    const int current = isThere ? number : next.track == number ? next.tracks.front() : next.track;
    setTracks (std::move (next.tracks), current);
}

void Selection::setTracks (std::vector<int> tracks, int current)
{
    auto next = state();
    if (next.track != current) { next.notes.clear(); next.device = 0; }
    tracks.push_back (current);
    sortUnique (tracks);
    next.track = current;
    next.tracks = std::move (tracks);
    apply (std::move (next));
}

void Selection::setDevice (int number)
{
    auto next = state();
    next.device = number;
    apply (std::move (next));
}

void Selection::setPattern (int number)
{
    auto next = state();
    if (next.pattern != number) next.notes.clear();
    next.pattern = number;
    apply (std::move (next));
}

void Selection::selectClip (int clip, int track, int pattern)
{
    apply ({ track, pattern, track == currentTrack ? currentDevice : 0, { track }, { clip }, {}, {} });
}

void Selection::toggleClip (int clip, int track, int pattern)
{
    auto next = state();
    next.notes.clear();

    if (toggle (next.clips, clip))
    {
        if (next.track != track) next.device = 0;
        next.track = track;
        next.tracks = { track };
        next.pattern = pattern;
    }

    apply (std::move (next));
}

void Selection::setClips (std::vector<int> clips)
{
    auto next = state();
    sortUnique (clips);
    next.clips = std::move (clips);
    next.notes.clear();
    apply (std::move (next));
}

void Selection::setNotes (std::vector<NoteKey> notes)
{
    auto next = state();
    for (auto& key : notes) if (key.pattern == newNumber) key.pattern = currentPattern;         // these may just have made the clip
    sortUnique (notes);
    next.notes = std::move (notes);
    if (! next.notes.empty()) next.clips.clear();
    apply (std::move (next));
}

void Selection::toggleNote (const NoteKey& key)
{
    auto next = state();
    toggle (next.notes, key);
    next.clips.clear();
    apply (std::move (next));
}

void Selection::setRange (std::optional<TimeRange> range)
{
    auto next = state();
    next.range = range;
    apply (std::move (next));
}

void Selection::clear()     { apply ({ currentTrack, currentPattern, currentDevice, trackSet, {}, {}, {} }); }
}
