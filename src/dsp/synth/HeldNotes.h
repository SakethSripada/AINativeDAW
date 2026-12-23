#pragma once

#include <array>
#include <cstdint>

namespace daw::dsp
{
/** The keys currently down, in the order they were pressed. Monophonic instruments use it to
    tell overlapping notes from separate ones and to return to an earlier key. */
class HeldNotes
{
public:
    struct Note
    {
        std::int32_t id = 0;
        float pitch = 60;
    };

    void clear()                    { count = 0; }
    bool isEmpty() const            { return count == 0; }
    const Note& latest() const      { return notes[count - 1]; }

    void press (std::int32_t id, float pitch)
    {
        release (id);

        if (count == notes.size())
            release (notes[0].id);

        notes[count++] = { id, pitch };
    }

    void release (std::int32_t id)
    {
        std::size_t kept = 0;

        for (std::size_t i = 0; i < count; ++i)
            if (notes[i].id != id)
                notes[kept++] = notes[i];

        count = kept;
    }

private:
    std::array<Note, 32> notes;
    std::size_t count = 0;
};
}
