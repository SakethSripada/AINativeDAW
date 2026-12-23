#include "Protocol.h"
#include "mcp/protocol/ToolDefinitions.h"
#include <algorithm>
#include <cctype>

namespace daw::mcp
{
namespace
{
constexpr const char* modernVersion = "2026-07-28";
constexpr const char* latestLegacyVersion = "2025-11-25";
constexpr const char* olderLegacyVersion = "2025-06-18";

constexpr const char* versionKey = "io.modelcontextprotocol/protocolVersion";
constexpr const char* clientKey = "io.modelcontextprotocol/clientInfo";
constexpr const char* capabilitiesKey = "io.modelcontextprotocol/clientCapabilities";
constexpr const char* serverKey = "io.modelcontextprotocol/serverInfo";

constexpr int parseError = -32700, invalidRequest = -32600, methodNotFound = -32601, invalidParams = -32602, unsupportedVersion = -32022;

constexpr const char* instructions = "Controls the project open in the DAW. Read 'song' first, then change it with edit. "
                                     "The user sees every change and can undo it.";

Json serverInfo()       { return { { "name", "ainativedaw" }, { "version", DAW_VERSION } }; }
Json capabilities()     { return { { "tools", Json::object() } }; }

/** A member that is an object, or an empty object. */
const Json& objectAt (const Json& parent, const char* name)
{
    static const Json empty = Json::object();
    const auto found = parent.find (name);
    return found != parent.end() && found->is_object() ? *found : empty;
}

/** Clients name themselves, so the name is kept short and plain, and can't be the user's. */
std::string safeClientName (const Json& info)
{
    std::string name;

    if (const auto given = info.find ("name"); given != info.end() && given->is_string())
        for (const unsigned char c : given->get_ref<const std::string&>())
            if (name.size() < 40) name += std::isalnum (c) || c == '.' || c == '_' ? (char) c : '-';

    auto lower = name;
    std::transform (lower.begin(), lower.end(), lower.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
    return lower.empty() || lower == "user" ? "agent" : name;
}
}

struct Protocol::Request
{
    Json id;
    std::string method;
    const Json& params;
    bool isModern = false;
    std::string client;
};

Protocol::Protocol (ToolHandler& t, Send s) : tools (t), send (std::move (s)) {}

Protocol::~Protocol()
{
    for (auto& [id, isCancelled] : calls) *isCancelled = true;
}

void Protocol::receive (std::string_view text)
{
    const auto message = parse (text);
    if (message.is_discarded())   return fail (nullptr, parseError, "not valid JSON, or nested too deeply");
    if (! message.is_object())    return fail (nullptr, invalidRequest, "expected one JSON-RPC object per line");

    const auto id = message.find ("id");
    const auto method = message.find ("method");
    const bool hasId = id != message.end() && (id->is_string() || id->is_number_integer());

    if (method == message.end() && (message.contains ("result") || message.contains ("error")))
        return;     // a response, but this server never asks anything

    if (message.value ("jsonrpc", Json()) != "2.0" || method == message.end() || ! method->is_string() || (id != message.end() && ! hasId))
        return fail (hasId ? &*id : nullptr, invalidRequest, "not a JSON-RPC 2.0 request");

    const auto& params = objectAt (message, "params");

    if (! hasId)
    {
        if (*method == "notifications/cancelled") cancel (params);
        return;
    }

    const auto& meta = objectAt (params, "_meta");
    Request request { *id, method->get<std::string>(), params, meta.contains (versionKey), clientName };

    if (request.isModern)
    {
        const auto& version = meta[versionKey];

        if (version != modernVersion)
            return fail (&*id, unsupportedVersion, "Unsupported protocol version",
                         { { "supported", Json::array ({ modernVersion, latestLegacyVersion, olderLegacyVersion }) }, { "requested", version } });

        if (const auto c = meta.find (capabilitiesKey); c == meta.end() || ! c->is_object())
            return fail (&*id, invalidParams, std::string ("_meta needs ") + capabilitiesKey);

        request.client = clientName = safeClientName (objectAt (meta, clientKey));
    }

    handle (request);
}

void Protocol::rejectTooLong()
{
    fail (nullptr, invalidRequest, "the message is larger than 1 MB; send the change in smaller parts");
}

void Protocol::handle (const Request& r)
{
    if (! r.isModern)
    {
        if (r.method == "initialize")   return initialise (r);
        if (r.method == "ping")         return respond (r, Json::object());

        if (! isInitialised)
            return fail (&r.id, invalidParams, std::string ("send initialize first, or put ") + versionKey + " in _meta. Supported versions: "
                                                   + modernVersion + ", " + latestLegacyVersion + ", " + olderLegacyVersion);
    }

    if (r.method == "tools/call")       return callTool (r);

    // The tools are the same for everyone and only change with the application.
    const auto addCacheHints = [] (Json result)
    {
        result["ttlMs"] = 3600000;
        result["cacheScope"] = "public";
        return result;
    };

    if (r.method == "tools/list")
    {
        Json result { { "tools", toolDefinitions() } };
        return respond (r, r.isModern ? addCacheHints (std::move (result)) : std::move (result));
    }

    if (r.method == "server/discover" && r.isModern)
        return respond (r, addCacheHints ({ { "supportedVersions", Json::array ({ modernVersion, latestLegacyVersion, olderLegacyVersion }) },
                                            { "capabilities", capabilities() }, { "instructions", instructions } }));

    fail (&r.id, methodNotFound, "Method not found");
}

void Protocol::initialise (const Request& r)
{
    const auto asked = r.params.value ("protocolVersion", Json());
    const bool isKnown = asked == latestLegacyVersion || asked == olderLegacyVersion;

    isInitialised = true;
    clientName = safeClientName (objectAt (r.params, "clientInfo"));

    // A client that can't use the version offered here disconnects, as the protocol asks of it.
    respond (r, { { "protocolVersion", isKnown ? asked : Json (latestLegacyVersion) }, { "capabilities", capabilities() },
                  { "serverInfo", serverInfo() }, { "instructions", instructions } });
}

void Protocol::callTool (const Request& r)
{
    const auto name = r.params.value ("name", Json());
    const auto& definitions = toolDefinitions();
    const auto tool = std::find_if (definitions.begin(), definitions.end(), [&] (auto& t) { return t["name"] == name; });

    if (tool == definitions.end())
        return fail (&r.id, invalidParams, "Unknown tool: " + print (name).substr (0, 60));

    const auto given = r.params.find ("arguments");
    if (given != r.params.end() && ! given->is_object())
        return fail (&r.id, invalidParams, "arguments must be an object");

    const auto key = print (r.id);
    if (calls.count (key) > 0)
        return fail (&r.id, invalidRequest, "a request with this id is still running");

    ToolCall call { name.get<std::string>(), objectAt (r.params, "arguments"), r.client };
    calls[key] = call.isCancelled;

    // The request refers to the message, which is gone by the time a slow tool replies.
    const auto reply = [weak = std::weak_ptr (self), key, id = r.id, isModern = r.isModern] (ToolResult result)
    {
        const auto alive = weak.lock();
        if (alive == nullptr) return;
        auto& protocol = **alive;
        if (protocol.calls.erase (key) == 0) return;      // cancelled

        Json content { { "content", Json::array ({ { { "type", "text" }, { "text", std::move (result.text) } } }) } };
        if (result.isError) content["isError"] = true;
        protocol.respond ({ id, {}, Json::object(), isModern, {} }, std::move (content));
    };

    if (auto status = checkArguments (*tool, call.arguments); ! status)
        return reply ({ "error: " + call.tool + " " + status.error().message, true });

    tools.call (std::move (call), reply);
}

void Protocol::cancel (const Json& params)
{
    const auto call = calls.find (print (params.value ("requestId", Json())));
    if (call == calls.end()) return;
    *call->second = true;
    calls.erase (call);
}

void Protocol::respond (const Request& r, Json result)
{
    if (r.isModern)
    {
        result["resultType"] = "complete";
        result["_meta"] = { { serverKey, serverInfo() } };
    }

    send (print ({ { "jsonrpc", "2.0" }, { "id", r.id }, { "result", std::move (result) } }));
}

void Protocol::fail (const Json* id, int code, const std::string& message, Json data)
{
    Json error { { "code", code }, { "message", message } };
    if (! data.is_null()) error["data"] = std::move (data);

    Json response { { "jsonrpc", "2.0" } };
    if (id != nullptr) response["id"] = *id;
    response["error"] = std::move (error);
    send (print (response));
}
}
