#pragma once

#include <atomic>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <semaphore>
#include <thread>

namespace daw::dsp
{
/** A list of objects that take a while to make, such as built-in tables and sounds. Each is made when
    it is first needed, and then kept. */
template <typename Object>
class BuiltOnDemand
{
public:
    using Build = std::function<std::shared_ptr<const Object>()>;

    /** Before anything is asked for. */
    void add (Build build)                      { entries.emplace_back().build = std::move (build); }

    /** Makes what isn't there yet, so not for the audio thread. */
    const Object& get (int index) const         { return entries[(std::size_t) index].get(); }

    /** For the audio thread: null if it isn't made yet, and then a worker makes it. */
    const Object* ifReady (int index) const
    {
        const auto& entry = entries[(std::size_t) index];
        const auto* found = entry.ready.load (std::memory_order_acquire);
        if (found == nullptr && ! entry.isWanted.exchange (true)) worker.wake.release();
        return found;
    }

    BuiltOnDemand() = default;

    ~BuiltOnDemand()
    {
        worker.isStopping = true;
        worker.wake.release();
        worker.thread.join();
    }

private:
    struct Entry
    {
        const Object& get() const
        {
            std::call_once (once, [this]
            {
                owned = build();
                ready.store (owned.get(), std::memory_order_release);
            });

            return *owned;
        }

        Build build;
        mutable std::once_flag once;
        mutable std::shared_ptr<const Object> owned;
        mutable std::atomic<const Object*> ready { nullptr };
        mutable std::atomic<bool> isWanted { false };
    };

    /** A thread of its own, because asking may not wait. */
    struct Worker
    {
        explicit Worker (const std::deque<Entry>& entries) : thread ([this, &entries]
        {
            for (wake.acquire(); ! isStopping; wake.acquire())
                for (auto& e : entries)
                    if (e.isWanted) (void) e.get();
        }) {}

        std::counting_semaphore<> wake { 0 };
        std::atomic<bool> isStopping { false };
        std::thread thread;                     // last, as it uses the others
    };

    std::deque<Entry> entries;                  // a deque, since an entry can't be moved
    mutable Worker worker { entries };
};
}
