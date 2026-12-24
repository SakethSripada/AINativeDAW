#pragma once

#include "dsp/Processor.h"
#include <algorithm>
#include <array>

namespace daw::dsp::arp
{
/** The keys an arpeggio is made of: those that are down and, with hold, the last ones that were. */
class Keys
{
public:
    static constexpr int most = 32;

    void clear()                        { count = 0; }
    bool isEmpty() const                { return count == 0; }
    int size() const                    { return count; }

    /** The keys in the order they were pressed. */
    const NoteEvent& played (int i) const   { return keys[(std::size_t) i].note; }

    /** The keys from the lowest up. */
    const NoteEvent& sorted (int i) const   { return keys[(std::size_t) order[(std::size_t) i]].note; }

    /** True if this is the first key of a new chord. */
    bool press (const NoteEvent& e)
    {
        const bool isFirst = std::none_of (keys.begin(), keys.begin() + count, [] (auto& k) { return k.isDown; });
        if (isFirst) count = 0;
        if (count < most) keys[(std::size_t) count++] = { e, true };
        sort();
        return isFirst;
    }

    void release (std::int32_t noteId, bool shouldHold)
    {
        for (auto& k : std::span (keys).first ((std::size_t) count))
            if (k.note.noteId == noteId) k.isDown = false;
        if (! shouldHold) dropReleased();
    }

    /** For when hold is switched off. */
    void dropReleased()
    {
        count = (int) (std::remove_if (keys.begin(), keys.begin() + count, [] (auto& k) { return ! k.isDown; }) - keys.begin());
        sort();
    }

    void slide (const NoteEvent& e)
    {
        for (auto& k : std::span (keys).first ((std::size_t) count))
            if (k.note.noteId == e.noteId && k.isDown) k.note.pitch = e.pitch;
        sort();
    }

private:
    struct Key { NoteEvent note; bool isDown = false; };

    std::array<Key, most> keys;
    std::array<int, most> order {};
    int count = 0;

    void sort()
    {
        for (int i = 0; i < count; ++i) order[(std::size_t) i] = i;
        std::sort (order.begin(), order.begin() + count, [this] (int a, int b)
        {
            const float left = keys[(std::size_t) a].note.pitch, right = keys[(std::size_t) b].note.pitch;
            return left != right ? left < right : a < b;
        });
    }
};
}
