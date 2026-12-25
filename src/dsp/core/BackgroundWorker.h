#pragma once

#include <atomic>
#include <functional>
#include <semaphore>
#include <thread>

namespace daw::dsp
{
/** A thread that does one kind of work whenever it is woken. The audio thread may wake it, as that never waits.

    Programs call endAll() before main() returns. Windows holds a lock while it destroys what is static, which a
    thread needs as well to make something static, so one that still works then would never end. */
class BackgroundWorker
{
public:
    explicit BackgroundWorker (std::function<void()> work);
    ~BackgroundWorker();

    BackgroundWorker (const BackgroundWorker&) = delete;
    BackgroundWorker& operator= (const BackgroundWorker&) = delete;

    void wake()                         { woken.release(); }

    /** Long work looks at this now and then. */
    bool isEnding() const               { return ending; }

    /** Waits for what is being done, and leaves the rest undone for good. */
    static void endAll();

private:
    const std::function<void()> work;
    std::counting_semaphore<> woken { 0 };
    std::atomic<bool> ending { false };
    std::thread thread;                 // last, as it uses the others

    void run();
    void end();
};
}
