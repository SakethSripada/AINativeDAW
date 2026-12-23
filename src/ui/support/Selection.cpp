#include "Selection.h"

namespace daw::ui
{
namespace
{
template <class T>
void sortUnique (std::vector<T>& list)
{
    std::sort (list.begin(), list.end());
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
    currentTrack = next.track;
    currentPattern = next.pattern;
    clipList = std::move (next.clips);
    noteList = std::move (next.notes);
    timeRange = next.range;
    listeners.call ([] (Listener& l) { l.selectionChanged(); });
}

bool Selection::hasClip (int number) const          { return std::binary_search (clipList.begin(), clipList.end(), number); }
bool Selection::hasNote (const NoteKey& key) const  { return std::binary_search (noteList.begin(), noteList.end(), key); }

void Selection::setTrack (int number)
{
    auto next = state();
    if (next.track != number) next.notes.clear();
    next.track = number;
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
    apply ({ track, pattern, { clip }, {}, {} });
}

void Selection::toggleClip (int clip, int track, int pattern)
{
    auto next = state();
    next.notes.clear();

    if (toggle (next.clips, clip))
    {
        next.track = track;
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

void Selection::clear()     { apply ({ currentTrack, currentPattern, {}, {}, {} }); }
}
