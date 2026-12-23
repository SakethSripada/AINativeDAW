#pragma once

#include "base/Result.h"
#include <juce_events/juce_events.h>

namespace daw
{
/** Does file work one job after another on a thread of its own, so the message thread never
    waits for a disk. Message thread only. */
class FileWorker
{
public:
    FileWorker() = default;

    /** Finishes what was asked for, but the callbacks don't come any more. */
    ~FileWorker()
    {
        *isAlive = false;
        while (auto* job = pool.getJob (0)) pool.waitForJobToFinish (job, -1);
    }

    /** The callback comes on the message thread. */
    void run (std::function<Status()> work, std::function<void (Status)> done = {})
    {
        pool.addJob ([work = std::move (work), done = std::move (done), alive = isAlive]
        {
            auto status = work();
            if (done) juce::MessageManager::callAsync ([alive, done, status = std::move (status)] { if (*alive) done (status); });
        });
    }

    bool isBusy() const         { return pool.getNumJobs() > 0; }

private:
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName ("Files").withNumberOfThreads (1) };
    std::shared_ptr<bool> isAlive = std::make_shared<bool> (true);      // message thread only

    JUCE_DECLARE_NON_COPYABLE (FileWorker)
};
}
