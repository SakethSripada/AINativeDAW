#pragma once

#include "dsp/impulse/ImpulseShaper.h"
#include "dsp/spectral/StagedConvolver.h"
#include <atomic>
#include <functional>
#include <mutex>

namespace daw::dsp
{
/** Makes the response that a convolver plays, on a thread that all devices share. The audio thread only
    says what it wants, as a few numbers, and the device says how to make a response of them. */
class KernelBuilder
{
public:
    static constexpr std::size_t numValues = 9;
    using Wish = std::array<float, numValues>;

    /** Called by one thread at a time, never the audio thread. The impulse is null unless the user has one. */
    using Make = std::function<ShapedImpulse (const Wish&, const ImpulsePtr& own, double sampleRate)>;

    KernelBuilder (StagedConvolver&, Make);
    ~KernelBuilder();

    /** Not the audio thread. Waits until the newest wish is fulfilled. Offline nothing happens by itself after
        that, only in buildNow(), so that a render is the same every time. */
    void prepare (double sampleRate, bool isOffline);

    /** Any thread, one at a time. Never waits. What is wanted is ready some time later. */
    void want (const Wish&);

    /** Any thread but the audio thread: takes the place of what the device makes until it is null again. */
    void setOwn (ImpulsePtr);

    /** Offline: does the work at once. True if there was any. */
    bool buildNow();

    /** Seconds, of the newest response. Any thread. */
    double length() const                                       { return state->seconds.load (std::memory_order_relaxed); }

    /** For drawing. Any thread but the audio thread. */
    std::shared_ptr<const ImpulseOutline> outline() const;

private:
    /** Outlives the device while the worker still has something to do for it. */
    struct State
    {
        std::array<std::atomic<float>, numValues> wanted {};
        std::atomic<unsigned> version { 1 }, built { 0 };
        std::atomic<bool> isOffline { false };
        std::atomic<double> rate { 0 }, seconds { 0 };                  // a rate of 0 means that nobody listens yet

        std::mutex building;                                    // held for as long as the work takes
        Make make;

        std::mutex mutex;                                       // held for a moment
        StagedConvolver* convolver = nullptr;
        ImpulsePtr own;
        std::shared_ptr<const ImpulseOutline> outline;

        bool isOutdated() const                                 { return rate > 0 && built != version; }
        bool build();
    };

    class Worker;
    static Worker& worker();
    void ask();

    const std::shared_ptr<State> state = std::make_shared<State>();
};
}
