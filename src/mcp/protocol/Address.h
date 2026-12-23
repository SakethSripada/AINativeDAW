#pragma once

#include <string>

namespace daw::mcp
{
/** Where this user's DAW listens unless told otherwise: a socket's path or a pipe's name.
    The environment variable DAW_MCP_SOCKET overrides it. */
std::string defaultAddress();
}
