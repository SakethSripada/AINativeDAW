#pragma once

#include "mcp/protocol/Protocol.h"
#include <asio.hpp>
#include <chrono>
#include <deque>
#include <vector>

namespace daw::mcp
{
/** Runs tool calls that arrive on the network thread on the message thread, and brings the
    replies back. Neither thread waits for the other.

    One call at a time is handed over, so the interface gets its turn between them. A call that
    hasn't begun after a while is dropped and says so: the client may repeat it. */
class MessageThreadQueue final : public ToolHandler,
                                 public std::enable_shared_from_this<MessageThreadQueue>
{
public:
    /** The handler is only used on the message thread, until close(). */
    explicit MessageThreadQueue (ToolHandler&);

    /** Network thread. */
    void call (ToolCall, Reply) override;

    /** Message thread. Calls that haven't begun never will. */
    void close()                    { handler = nullptr; }

    asio::io_context network;

    static constexpr std::chrono::seconds patience { 10 };

private:
    struct Job
    {
        Job (ToolCall c, Reply r) : call (std::move (c)), reply (std::move (r)) {}

        ToolCall call;
        Reply reply;
        std::chrono::steady_clock::time_point arrival = std::chrono::steady_clock::now();
        std::atomic<bool> isTaken { false };        // by the message thread or by dropLateJobs(), whichever is first
    };

    ToolHandler* handler;
    std::deque<std::shared_ptr<Job>> jobs;
    std::vector<std::shared_ptr<Job>> watched;      // that may not have begun
    asio::steady_timer watch { network };
    bool isHandingOver = false;

    void handOverNext();
    void dropLateJobs();
    void run (const std::shared_ptr<Job>&);
};
}
