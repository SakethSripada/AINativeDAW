#include "Bridge.h"

namespace daw::mcp
{
namespace
{
/** For the introduction when it is repeated. The client doesn't see the reply. */
constexpr const char* introductionId = "daw-mcp:initialize";

/** The id as text, or nothing if the message is not a request or a reply. */
std::string idOf (const Json& message)
{
    if (! message.is_object()) return {};
    const auto id = message.find ("id");
    return id != message.end() && (id->is_string() || id->is_number_integer()) ? print (*id) : std::string();
}

std::string methodOf (const Json& message)
{
    if (! message.is_object()) return {};
    const auto method = message.find ("method");
    return method != message.end() && method->is_string() ? method->get<std::string>() : std::string();
}
}

Bridge::Bridge (std::string a, asio::io_context& c, Protocol::Send send)
    : address (std::move (a)), context (c), toClient (std::move (send)),
      offline (*this, [this] (std::string message) { if (! isOfflineMuted) toClient (std::move (message)); }) {}

Bridge::~Bridge()
{
    if (application != nullptr) application->close();
}

void Bridge::receive (const std::string& message)
{
    const auto json = parse (message);
    const auto method = methodOf (json);
    const bool isConnected = connect();

    if (method == "initialize")
    {
        // Both sides have to know the client, whichever of them answers it now.
        introduction = message;
        isOfflineMuted = isConnected;
        offline.receive (message);
        isOfflineMuted = false;
    }
    else if (! isConnected)
    {
        offline.receive (message);
    }

    if (! isConnected) return;

    if (method == "notifications/cancelled" && json.contains ("params") && json["params"].contains ("requestId"))
        pending.erase (print (json["params"]["requestId"]));

    if (const auto id = idOf (json); ! id.empty() && ! method.empty())
        pending[id] = message;

    application->send (message);
}

bool Bridge::connect()
{
    if (application != nullptr) return true;

    auto socket = connectTo (address, context);
    if (! socket)
    {
        problem = "the DAW isn't running, or has no project open. Ask the user to open one, then try again (" + socket.error().message + ")";
        return false;
    }

    application = std::make_shared<MessageStream> (std::move (*socket));
    application->start ({ [this] (std::string_view message) { receiveFromApplication (message); },
                          [this] { lost(); },
                          [this] { lost(); } });

    if (! introduction.empty())
    {
        auto again = parse (introduction);
        again["id"] = introductionId;
        application->send (print (again));
    }

    return true;
}

void Bridge::receiveFromApplication (std::string_view message)
{
    const auto id = idOf (parse (message));
    if (id == print (introductionId)) return;
    pending.erase (id);
    toClient (std::string (message));
}

void Bridge::lost()
{
    application->close();
    application = nullptr;
    problem = "the DAW closed before it answered, so the change may or may not have been made. Read the project again when it is back";

    for (auto& [id, message] : std::exchange (pending, {})) offline.receive (message);
}

void Bridge::call (ToolCall, Reply reply)
{
    reply ({ "error: " + problem, true });
}
}
