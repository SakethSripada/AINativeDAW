#pragma once

#include "dsp/synth/Wavetable.h"
#include <atomic>
#include <cstdint>

namespace daw::dsp::wavetable
{
/** Hands wavetables to the audio thread without locks. A replaced table is kept until enough
    audio has played for every voice to have faded away from it, and is freed on the thread
    that calls set(). */
class UserTable
{
public:
    /** One thread at a time, not the audio thread. Null goes back to the built-in table. */
    void set (std::shared_ptr<const Wavetable> table)
    {
        const auto now = samplesPlayed.load (std::memory_order_acquire);
        std::erase_if (kept, [now] (const Kept& k) { return k.isReplaced && now - k.replacedAt > safeAge; });

        for (auto& k : kept)
            if (! k.isReplaced)
            {
                k.isReplaced = true;
                k.replacedAt = now;
            }

        current.store (table.get(), std::memory_order_release);

        if (table != nullptr)
            kept.push_back ({ std::move (table) });
    }

    /** Audio thread. */
    const Wavetable* get() const        { return current.load (std::memory_order_acquire); }
    void advance (int samples)          { samplesPlayed.fetch_add ((std::uint64_t) samples, std::memory_order_release); }

private:
    static constexpr std::uint64_t safeAge = 192000;        // changes fade within 20 ms at any rate

    struct Kept
    {
        std::shared_ptr<const Wavetable> table;
        bool isReplaced = false;
        std::uint64_t replacedAt = 0;
    };

    std::vector<Kept> kept;
    std::atomic<const Wavetable*> current { nullptr };
    std::atomic<std::uint64_t> samplesPlayed { 0 };
};
}
