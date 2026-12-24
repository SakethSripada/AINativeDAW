#pragma once

#include "dsp/Processor.h"
#include <algorithm>
#include <array>

namespace daw::dsp
{
/** Which held key sounds when only one can. */
enum class NotePriority { last, low, high };

/** The keys currently down, in the order they were pressed. Monophonic instruments use it to
    tell overlapping notes from separate ones and to return to an earlier key. */
class HeldNotes
{
public:
    void clear()                    { count = 0; }
    bool isEmpty() const            { return count == 0; }

    /** There must be one. */
    const NoteEvent& latest() const { return notes[count - 1]; }

    void press (const NoteEvent& note)
    {
        release (note.noteId);

        if (count == notes.size())
            release (notes[0].noteId);

        notes[count++] = note;
    }

    void release (std::int32_t noteId)
    {
        const auto end = notes.begin() + (std::ptrdiff_t) count;
        count = (std::size_t) (std::remove_if (notes.begin(), end, [=] (auto& n) { return n.noteId == noteId; }) - notes.begin());
    }

    /** For a key that is down but not heard, which comes back with its bend. */
    void bend (const NoteEvent& e)
    {
        if (auto* note = find (e.noteId))
            note->bendSemitones = e.bendSemitones;
    }

    /** Null when the key isn't down. */
    NoteEvent* find (std::int32_t noteId)
    {
        const auto end = notes.begin() + (std::ptrdiff_t) count;
        const auto found = std::find_if (notes.begin(), end, [=] (auto& n) { return n.noteId == noteId; });
        return found == end ? nullptr : &*found;
    }

    /** The key that should sound. There must be one. */
    const NoteEvent& chosen (NotePriority priority) const
    {
        const auto end = notes.begin() + (std::ptrdiff_t) count;
        const auto isLower = [] (const NoteEvent& a, const NoteEvent& b) { return a.pitch < b.pitch; };

        switch (priority)
        {
            case NotePriority::low:     return *std::min_element (notes.begin(), end, isLower);
            case NotePriority::high:    return *std::max_element (notes.begin(), end, isLower);
            case NotePriority::last:    break;
        }

        return latest();
    }

private:
    std::array<NoteEvent, 128> notes;
    std::size_t count = 0;
};
}
