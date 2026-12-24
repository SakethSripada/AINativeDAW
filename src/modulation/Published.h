#pragma once

#include <atomic>
#include <memory>
#include <vector>

namespace daw::modulation
{
/** Hands immutable values from the message thread to any number of audio threads at once, none of
    which wait or free memory. dsp::Handoff does the same for a single reader. */
template <class T>
class Published
{
public:
    Published() = default;
    ~Published()                { delete current.load(); }

    Published (const Published&) = delete;
    Published& operator= (const Published&) = delete;

    /** Keeps the value alive while it is read. Null until something has been published. */
    class Reader
    {
    public:
        explicit Reader (const Published& p) : owner (p)    { owner.readers.fetch_add (1); value = owner.current.load(); }
        ~Reader()                                           { owner.readers.fetch_sub (1); }

        Reader (const Reader&) = delete;
        Reader& operator= (const Reader&) = delete;

        const T* get() const    { return value; }

    private:
        const Published& owner;
        const T* value;
    };

    /** Message thread. */
    void publish (std::unique_ptr<const T> next)
    {
        replaced.emplace_back (current.exchange (next.release()));

        // Whoever could still see an old value was counted before the exchange. If somebody is
        // reading right now, the old ones wait for the next time.
        if (readers.load() == 0) replaced.clear();
    }

private:
    std::atomic<const T*> current { nullptr };
    mutable std::atomic<int> readers { 0 };
    std::vector<std::unique_ptr<const T>> replaced;
};
}
