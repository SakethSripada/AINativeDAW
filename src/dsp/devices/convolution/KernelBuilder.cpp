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
            for (auto& s : list) if (! isStopping) s->build();
        }
    }
};

KernelBuilder::Worker& KernelBuilder::worker()
{
    (void) SpaceLibrary::shared();      // has to outlive the thread
    static Worker instance;
    return instance;
}

KernelBuilder::KernelBuilder (StagedConvolver& c)
{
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

    // Nothing goes on working for a device that is gone.
    const std::scoped_lock wait (state->building);
}

void KernelBuilder::prepare (double sampleRate)
{
    if (state->rate.exchange (sampleRate) != sampleRate) ++state->version;
    state->build();
}

void KernelBuilder::want (int space, const ImpulseShape& s)
{
    const std::array values { (float) space, (float) s.size, (float) s.decay, (float) s.lowDecay, (float) s.highDecay, (float) s.attackSeconds, (float) s.length,
                              s.isReversed ? 1.0f : 0.0f, s.isTrueStereo ? 1.0f : 0.0f };
    bool isNew = false;
    for (std::size_t i = 0; i < values.size(); ++i) isNew |= state->wanted.values[i].exchange (values[i]) != values[i];
    if (! isNew) return;

    // Whoever reads a mixture of old and new values finds this changed afterward and starts again.
    ++state->version;
    if (state->rate > 0) worker().ask();
}

void KernelBuilder::setOwn (ImpulsePtr impulse)
{
    {
        const std::scoped_lock hold (state->mutex);
        if (state->own == impulse) return;
        state->own = std::move (impulse);
    }
    ++state->version;
    if (state->rate > 0) worker().ask();
}

bool KernelBuilder::buildNow()          { return state->build(); }

std::shared_ptr<const ImpulseOutline> KernelBuilder::outline() const
{
    const std::scoped_lock hold (state->mutex);
    return state->outline;
}

bool KernelBuilder::State::build()
{
    const std::scoped_lock busy (building);
    if (! isOutdated()) return false;

    while (isOutdated())
    {
        const unsigned now = version;
        const auto value = [&] (std::size_t i) { return (double) wanted.values[i].load(); };
        const ImpulseShape shape { value (1), value (2), value (3), value (4), value (5), value (6), value (7) > 0.5, value (8) > 0.5 };
        ImpulsePtr impulse;
        {
            const std::scoped_lock hold (mutex);
            if (convolver == nullptr) return false;
            impulse = own;
        }

        if (impulse == nullptr) impulse = SpaceLibrary::shared().space ((int) value (0));
        auto made = shaper.shape (impulse, shape, rate);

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
