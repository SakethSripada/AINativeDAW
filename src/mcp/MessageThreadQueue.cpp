#include "MessageThreadQueue.h"
#include <juce_events/juce_events.h>

namespace daw::mcp
{
MessageThreadQueue::MessageThreadQueue (ToolHandler& h) : handler (&h) {}

void MessageThreadQueue::call (ToolCall c, Reply reply)
{
    jobs.push_back (std::make_shared<Job> (std::move (c), std::move (reply)));
    watched.push_back (jobs.back());
    if (watched.size() == 1) dropLateJobs();
    handOverNext();
}

void MessageThreadQueue::dropLateJobs()
{
    const auto now = std::chrono::steady_clock::now();
    std::erase_if (watched, [] (auto& job) { return job->isTaken.load(); });

    for (auto& job : watched)
        if (now - job->arrival > patience && ! job->isTaken.exchange (true))
            job->reply ({ "error: the DAW is busy, perhaps with a dialog or a render. Nothing was done; try again", true });

    if (watched.empty()) return;
    watch.expires_after (std::chrono::seconds (1));
    watch.async_wait ([this] (asio::error_code error) { if (! error) dropLateJobs(); });
}

void MessageThreadQueue::handOverNext()
{
    while (! isHandingOver && ! jobs.empty())
    {
        const auto job = std::move (jobs.front());
        jobs.pop_front();
        if (job->isTaken || *job->call.isCancelled) continue;

        // What is posted to the network context must not own this object, which owns the context.
        isHandingOver = juce::MessageManager::callAsync ([self = shared_from_this(), job]
        {
            self->run (job);
            asio::post (self->network, [raw = self.get()] { raw->isHandingOver = false; raw->handOverNext(); });
        });

        if (! isHandingOver) job->reply ({ "error: the DAW is closing", true });
    }
}

void MessageThreadQueue::run (const std::shared_ptr<Job>& job)
{
    if (handler == nullptr || job->isTaken.exchange (true)) return;

    const auto reply = [weak = weak_from_this(), job] (ToolResult result)
    {
        if (const auto self = weak.lock())
            asio::post (self->network, [job, result = std::move (result)]() mutable
            {
                job->reply (std::move (result));
            });
    };

    try
    {
        handler->call (job->call, reply);
    }
    catch (const std::exception& e)
    {
        reply ({ std::string ("error: ") + e.what(), true });
    }
}
}
