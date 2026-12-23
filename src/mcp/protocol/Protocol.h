#pragma once

#include "mcp/protocol/Json.h"
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <string_view>

namespace daw::mcp
{
struct ToolResult
{
    std::string text;
    bool isError = false;
};

struct ToolCall
{
    std::string tool;                           // one of toolDefinitions(), with arguments that fit its schema
    Json arguments;
    std::string client;                         // what the client calls itself, made safe to show. Never "user"

    /** Set when nobody wants the answer any more. A call that hasn't begun shouldn't. */
    std::shared_ptr<std::atomic<bool>> isCancelled = std::make_shared<std::atomic<bool>> (false);
};

class ToolHandler
{
public:
    using Reply = std::function<void (ToolResult)>;

    virtual ~ToolHandler() = default;

    /** Replies once, now or later, on the thread that called this. */
    virtual void call (ToolCall, Reply) = 0;
};

/** One client's side of the Model Context Protocol, whatever carries the messages.

    Speaks 2026-07-28, where every request describes itself, and 2025-11-25 and 2025-06-18, where
    the client introduces itself with "initialize". Use it on one thread only. */
class Protocol
{
public:
    using Send = std::function<void (std::string message)>;

    Protocol (ToolHandler&, Send);
    ~Protocol();                                // cancels the calls that are still running
    Protocol (const Protocol&) = delete;
    Protocol& operator= (const Protocol&) = delete;

    /** Handles one message: a JSON object, without a line end. */
    void receive (std::string_view message);

    /** Answers a message that was too long to read. */
    void rejectTooLong();

    std::size_t callsInProgress() const         { return calls.size(); }

    /** What the client calls itself, made safe to show, or "agent" until it has said so. */
    const std::string& client() const           { return clientName; }

private:
    struct Request;

    ToolHandler& tools;
    Send send;
    bool isInitialised = false;
    std::string clientName = "agent";           // from "initialize", or the latest request

    // Replies that arrive after the client has gone find this empty.
    std::shared_ptr<Protocol*> self = std::make_shared<Protocol*> (this);
    std::map<std::string, std::shared_ptr<std::atomic<bool>>> calls;        // by request id, as JSON

    void handle (const Request&);
    void initialise (const Request&);
    void callTool (const Request&);
    void cancel (const Json& params);
    void respond (const Request&, Json result);
    void fail (const Json* id, int code, const std::string& message, Json data = {});
};
}
