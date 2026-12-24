#pragma once

#include "dsp/Processor.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <span>

namespace daw::devices
{
/** Which keys a device is given, for displays that move with the notes. The audio thread writes and any other may
    read. Each key is one word, so what is read of it belongs together. */
class PlayedKeys
{
public:
    static constexpr int numKeys = 128;

    struct Key
    {
        std::uint32_t strikes = 0;                      // since the device was made; goes around after 16 million
        float velocity = 0;                             // of the last strike
        bool isHeld = false;
    };

    Key at (int key) const
    {
        const auto word = words[(std::size_t) key].load (std::memory_order_relaxed);
        return { word >> 8, (float) ((word >> 1) & 127) / 127.0f, (word & 1) != 0 };
    }

    /** Audio thread. */
    void take (std::span<const dsp::NoteEvent>);
    void releaseAll();

private:
    struct Note { std::int32_t id = 0; std::uint8_t key = 0; };

    std::array<std::atomic<std::uint32_t>, (std::size_t) numKeys> words {};
    std::array<Note, 128> held {};                      // audio thread, like what follows
    std::size_t numHeld = 0;

    void setHeld (std::uint8_t key, bool);
    Note* find (std::int32_t id);
    bool isAnyOn (std::uint8_t key) const;
};
}
