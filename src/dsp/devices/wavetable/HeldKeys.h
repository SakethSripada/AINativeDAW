#pragma once

#include "dsp/devices/wavetable/Parameters.h"
#include <algorithm>

namespace daw::dsp::wavetable
{
/** The keys that are down, in the order they were pressed. */
class HeldKeys
{
public:
    void clear()                        { count = 0; }
    bool isEmpty() const                { return count == 0; }

    void press (const NoteEvent& e)
    {
        lift (e.noteId);

        if (count == keys.size())
        {
            std::move (keys.begin() + 1, keys.end(), keys.begin());
            --count;
        }

        keys[count++] = e;
    }

    void lift (std::int32_t id)
    {
        const auto end = keys.begin() + (std::ptrdiff_t) count;
        count = (std::size_t) (std::remove_if (keys.begin(), end, [id] (const NoteEvent& k) { return k.noteId == id; }) - keys.begin());
    }

    /** Null when the key isn't down. */
    NoteEvent* find (std::int32_t id)
    {
        const auto end = keys.begin() + (std::ptrdiff_t) count;
        const auto found = std::find_if (keys.begin(), end, [id] (const NoteEvent& k) { return k.noteId == id; });
        return found == end ? nullptr : &*found;
    }

    /** The key that should sound when only one can. There must be one. */
    const NoteEvent& chosen (NotePriority priority) const
    {
        const auto end = keys.begin() + (std::ptrdiff_t) count;
        const auto isLower = [] (const NoteEvent& a, const NoteEvent& b) { return a.pitch < b.pitch; };

        switch (priority)
        {
            case NotePriority::low:     return *std::min_element (keys.begin(), end, isLower);
            case NotePriority::high:    return *std::max_element (keys.begin(), end, isLower);
            case NotePriority::last:    break;
        }

        return keys[count - 1];
    }

private:
    std::array<NoteEvent, 128> keys;
    std::size_t count = 0;
};
}
