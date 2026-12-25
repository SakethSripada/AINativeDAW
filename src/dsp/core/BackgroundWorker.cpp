#include "BackgroundWorker.h"
#include <mutex>
#include <vector>

namespace daw::dsp
{
namespace
{
struct Workers
{
    std::mutex mutex;
    std::vector<BackgroundWorker*> list;
};

/** Made by the first worker, so it outlives them all. */
Workers& workers()
{
    static Workers instance;
    return instance;
}
}

BackgroundWorker::BackgroundWorker (std::function<void()> w) : work (std::move (w))
{
    {
        auto& all = workers();
        const std::scoped_lock hold (all.mutex);
        all.list.push_back (this);
    }
    thread = std::thread ([this] { run(); });
}

BackgroundWorker::~BackgroundWorker()
{
    {
        auto& all = workers();
        const std::scoped_lock hold (all.mutex);
        std::erase (all.list, this);
    }
    end();
}

void BackgroundWorker::run()
{
    for (woken.acquire(); ! ending; woken.acquire()) work();
}

void BackgroundWorker::end()
{
    ending = true;
    woken.release();
    if (thread.joinable()) thread.join();
}

void BackgroundWorker::endAll()
{
    std::vector<BackgroundWorker*> list;
    {
        auto& all = workers();
        const std::scoped_lock hold (all.mutex);        // not while waiting, as the work may make another worker
        list = all.list;
    }
    for (auto* w : list) w->ending = true;
    for (auto* w : list) w->end();
}
}
