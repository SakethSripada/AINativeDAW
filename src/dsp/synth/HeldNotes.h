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
    /** The pitch wheel stays where it is. */
    void clear()                    { count = 0; }
    bool isEmpty() const            { return count == 0; }
    std::size_t size() const        { return count; }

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

    /** Follows the keys through all events before an offset, and takes those from the front of the list. */
    void take (std::span<const NoteEvent>& events, int before)
    {
        for (; ! events.empty() && events.front().sampleOffset < before; events = events.subspan (1))
            switch (const auto& e = events.front(); e.type)
            {
                case NoteEvent::Type::on:       press (e); break;
                case NoteEvent::Type::off:      release (e.noteId); break;
                case NoteEvent::Type::allOff:   clear(); break;
                case NoteEvent::Type::noteBend: bend (e); break;
                case NoteEvent::Type::pitchBend: wheel = e.bendSemitones; break;
                case NoteEvent::Type::slide:    if (auto* note = find (e.noteId)) note->pitch = e.pitch; break;
                default:                        break;
            }
    }

    /** For a key that is down but not heard, which comes back with its bend. */
    void bend (const NoteEvent& e)
    {
        if (auto* note = find (e.noteId))
            note->bendSemitones = e.bendSemitones;
    }

    /** Where a key is now, with everything that bends it. Knows the pitch wheel only through take(). */
    double pitchOf (const NoteEvent& note) const    { return (double) note.pitch + note.bendSemitones + wheel; }

    /** Null when the key isn't down. */
    NoteEvent* find (std::int32_t noteId)
    {
        const auto end = notes.begin() + (std::ptrdiff_t) count;
        const auto found = std::find_if (notes.begin(), end, [=] (auto& n) { return n.noteId == noteId; });
        return found == end ? nullptr : &*found;
    }

    /** From the first that was pressed to the last. */
    template <typename Function>
    void forEach (Function&& function) const
    {
        for (std::size_t i = 0; i < count; ++i)
            function (notes[i]);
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
    float wheel = 0;                // in semitones
};
}
