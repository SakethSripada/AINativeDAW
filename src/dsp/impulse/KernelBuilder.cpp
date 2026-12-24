#include "KernelBuilder.h"
#include "dsp/impulse/SpaceLibrary.h"
#include <semaphore>
#include <thread>

namespace daw::dsp
{
/** A thread of its own, because the audio thread asks it and may not wait. */
class KernelBuilder::Worker
{
public:
    Worker() : thread ([this] { run(); }) {}

    ~Worker()
    {
        isStopping = true;
        wake.release();
        thread.join();
    }

    void add (std::shared_ptr<State> s)
    {
        const std::scoped_lock hold (mutex);
        states.push_back (std::move (s));
    }

    void remove (const std::shared_ptr<State>& s)
    {
        const std::scoped_lock hold (mutex);
        std::erase (states, s);
    }

    void ask()                          { if (! isAsked.exchange (true)) wake.release(); }

private:
    std::mutex mutex;
    std::vector<std::shared_ptr<State>> states;
    std::counting_semaphore<> wake { 0 };
    std::atomic<bool> isAsked { false }, isStopping { false };
    std::thread thread;                 // last, as it uses the others

    void run()
    {
        for (wake.acquire(); ! isStopping; wake.acquire())
        {
            isAsked = false;
            std::vector<std::shared_ptr<State>> list;
            {
                const std::scoped_lock hold (mutex);
                list = states;
            }
            for (auto& s : list) if (! isStopping && s->build() && s->isOutdated()) ask();       // each has its turn, however often one changes
        }
    }
};

KernelBuilder::Worker& KernelBuilder::worker()
{
    (void) SpaceLibrary::shared();      // has to outlive the thread
    static Worker instance;
    return instance;
}

KernelBuilder::KernelBuilder (StagedConvolver& c, Make m)
{
    state->make = std::move (m);
    state->convolver = &c;
    worker().add (state);
}

KernelBuilder::~KernelBuilder()
{
    worker().remove (state);
    {
        const std::scoped_lock hold (state->mutex);
        state->convolver = nullptr;
    }
}

void KernelBuilder::ask()
{
    if (state->rate > 0 && ! state->isOffline) worker().ask();
}

void KernelBuilder::prepare (double sampleRate, bool isOffline)
{
    state->isOffline = isOffline;
    if (state->rate.exchange (sampleRate) != sampleRate) ++state->version;
    (void) buildNow();
}

void KernelBuilder::want (const Wish& values)
{
    bool isNew = false;
    for (std::size_t i = 0; i < values.size(); ++i) isNew |= state->wanted[i].exchange (values[i]) != values[i];
    if (! isNew) return;

    // Whoever reads a mixture of old and new values finds this changed afterward and starts again.
    ++state->version;
    ask();
}

void KernelBuilder::setOwn (ImpulsePtr impulse)
{
    {
        const std::scoped_lock hold (state->mutex);
        if (state->own == impulse) return;
        state->own = std::move (impulse);
    }
    ++state->version;
    ask();
}

bool KernelBuilder::buildNow()
{
    bool hasBuilt = false;
    while (state->build()) hasBuilt = true;
    return hasBuilt;
}

std::shared_ptr<const ImpulseOutline> KernelBuilder::outline() const
{
    const std::scoped_lock hold (state->mutex);
    return state->outline;
}

bool KernelBuilder::State::build()
{
    const std::scoped_lock busy (building);
    if (! isOutdated()) return false;

    {
        const unsigned now = version;
        Wish wish;
        for (std::size_t i = 0; i < wish.size(); ++i) wish[i] = wanted[i];
        ImpulsePtr impulse;
        {
            const std::scoped_lock hold (mutex);
            if (convolver == nullptr) return false;
            impulse = own;
        }

        auto made = make (wish, impulse, rate);

        const std::scoped_lock hold (mutex);
        if (convolver == nullptr) return false;
        seconds = made.outline->seconds;
        outline = std::move (made.outline);
        convolver->setKernel (std::move (made.kernel));
        built = now;
    }

    return true;
}
}
