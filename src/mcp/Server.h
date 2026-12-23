#pragma once

#include "mcp/protocol/Protocol.h"
#include "base/Result.h"

namespace daw::mcp
{
/** Lets programs of the current user, such as daw-mcp, call the tools over a local socket.

    Create, start and destroy it on the message thread. The network has a thread of its own,
    which hands each call to the message thread. */
class Server
{
public:
    explicit Server (ToolHandler&);
    ~Server();                      // disconnects everyone

    /** Listens at defaultAddress() if no address is given. */
    Status start (std::string address = {});

    /** What those who are connected call themselves. */
    std::vector<std::string> clients() const;

    static constexpr std::size_t maxClients = 16;
    static constexpr std::size_t maxUnanswered = 32;        // per client; it has to wait to send more

private:
    struct Network;
    std::unique_ptr<Network> network;
};
}
