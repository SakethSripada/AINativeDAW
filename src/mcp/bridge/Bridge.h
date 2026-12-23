#pragma once

#include "mcp/protocol/MessageStream.h"
#include "mcp/protocol/Protocol.h"

namespace daw::mcp
{
/** Passes messages between a client and the application.

    While the application isn't running it answers the client itself, so that the client can start
    first, and connects as soon as there is something to connect to. One thread only. */
class Bridge final : private ToolHandler
{
public:
    Bridge (std::string address, asio::io_context&, Protocol::Send toClient);
    ~Bridge() override;

    void receive (const std::string& message);
    void rejectTooLong()                        { offline.rejectTooLong(); }

    std::size_t unanswered() const              { return pending.size(); }

private:
    std::string address, problem;
    asio::io_context& context;
    Protocol::Send toClient;
    Protocol offline;
    std::shared_ptr<MessageStream> application;

    std::string introduction;                       // the client's "initialize", repeated on every new connection
    std::map<std::string, std::string> pending;     // requests sent to the application, by id
    bool isOfflineMuted = false;

    bool connect();
    void lost();
    void receiveFromApplication (std::string_view message);

    void call (ToolCall, Reply) override;
};
}
