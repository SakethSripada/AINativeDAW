#pragma once

#include "dsp/impulse/ImpulseShaper.h"
#include "dsp/spectral/StagedConvolver.h"
#include <atomic>
#include <mutex>

namespace daw::dsp
{
/** Makes the response that a convolver plays from a space and what is to be done to it, on a thread that
    all devices share. The audio thread only says what it wants. */
class KernelBuilder
{
public:
    explicit KernelBuilder (StagedConvolver&);
    ~KernelBuilder();

    /** Not the audio thread. Waits until the newest wish is fulfilled. */
    void prepare (double sampleRate);

    /** Any thread, one at a time. Never waits. What is wanted is ready some time later. */
    void want (int space, const ImpulseShape&);

    /** Any thread but the audio thread: takes the place of the built-in space until it is null again. */
    void setOwn (ImpulsePtr);

    /** Offline: does the work at once. True if there was any. */
    bool buildNow();

    /** Seconds, of the newest response. Any thread. */
    double length() const                                       { return state->seconds.load (std::memory_order_relaxed); }

    /** For drawing. Any thread but the audio thread. */
    std::shared_ptr<const ImpulseOutline> outline() const;

private:
    struct Shape { std::array<std::atomic<float>, 9> values {}; };

    /** Outlives the device while the worker still has something to do for it. */
    struct State
    {
        Shape wanted;
        std::atomic<unsigned> version { 1 }, built { 0 };
        std::atomic<double> rate { 0 }, seconds { 0 };                  // a rate of 0 means that nobody listens yet

        std::mutex building;                                    // held for as long as the work takes
        ImpulseShaper shaper;

        std::mutex mutex;                                       // held for a moment
        StagedConvolver* convolver = nullptr;
        ImpulsePtr own;
        std::shared_ptr<const ImpulseOutline> outline;

        bool isOutdated() const                                 { return rate > 0 && built != version; }
        bool build();
    };

    class Worker;
    static Worker& worker();

    const std::shared_ptr<State> state = std::make_shared<State>();
};
}
