#pragma once

#include <atomic>
#include <memory>

namespace daw::dsp
{
/** Passes read-only data from the message thread to the audio thread. The audio thread
    never waits, allocates or frees: what it has finished with goes back to be deleted by the
    message thread. */
template <typename T>
class Handoff
{
public:
    Handoff() = default;
    Handoff (const Handoff&) = delete;
    Handoff& operator= (const Handoff&) = delete;

    ~Handoff()
    {
        delete incoming.load();
        delete retired.load();
        delete inUse;
    }

    /** Message thread. Replaces anything the audio thread hasn't picked up yet. */
    void publish (std::unique_ptr<const T> value)
    {
        delete retired.exchange (nullptr, std::memory_order_acquire);
        delete incoming.exchange (value.release(), std::memory_order_acq_rel);
    }

    /** Audio thread. Switches to the newest value; true when there was one. */
    bool update()
    {
        // With the last value still waiting to be deleted there is nowhere to put the current
        // one. publish() empties the slot before it fills the other, so this can't last.
        if (retired.load (std::memory_order_acquire) != nullptr)
            return false;

        const T* next = incoming.exchange (nullptr, std::memory_order_acq_rel);

        if (next == nullptr)
            return false;

        retired.store (inUse, std::memory_order_release);
        inUse = next;
        return true;
    }

    /** Audio thread. Null until the first update(). */
    const T* get() const    { return inUse; }

private:
    std::atomic<const T*> incoming { nullptr }, retired { nullptr };
    const T* inUse = nullptr;
};
}
