#pragma once

#include "base/Result.h"
#include <asio.hpp>
#include <functional>
#include <memory>

/** A connection between two programs of the same user on this computer: a Unix domain socket, or a
    named pipe on Windows. JUCE's NamedPipe isn't used because any user may open the one it makes,
    and it serves a single client. */
namespace daw::mcp
{
#ifdef _WIN32
using LocalSocket = asio::windows::stream_handle;
#else
using LocalSocket = asio::local::stream_protocol::socket;
#endif

/** Where this user's DAW listens unless told otherwise: a socket's path or a pipe's name.
    The environment variable DAW_MCP_SOCKET overrides it. */
std::string defaultAddress();

/** Fails if nothing listens there, or if what does belongs to another user. */
Result<LocalSocket> connectTo (const std::string& address, asio::io_context&);

/** Listens until it is destroyed. */
class LocalListener
{
public:
    /** Calls the function on the context's thread for each client. Fails if another program is
        listening at the address. */
    static Result<std::unique_ptr<LocalListener>> open (const std::string& address, asio::io_context&,
                                                        std::function<void (LocalSocket)>);
    virtual ~LocalListener() = default;
};
}
