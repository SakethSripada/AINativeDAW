#include "mcp/protocol/LineReader.h"
#include "mcp/protocol/Protocol.h"
#include "mcp/protocol/ToolDefinitions.h"
#include <catch2/catch_test_macros.hpp>
#include <vector>

using namespace daw::mcp;

namespace
{
struct FakeTools final : ToolHandler
{
    std::vector<std::pair<ToolCall, Reply>> calls;
    void call (ToolCall c, Reply r) override    { calls.emplace_back (std::move (c), std::move (r)); }
};

struct Client
{
    FakeTools tools;
    std::vector<Json> sent;
    std::unique_ptr<Protocol> protocol = std::make_unique<Protocol> (tools, [this] (std::string m)
    {
        if (m.find ('\n') != std::string::npos) throw std::logic_error ("a line end inside a message");
        sent.push_back (Json::parse (m));
    });

    Json ask (const std::string& message)
    {
        const auto before = sent.size();
        protocol->receive (message);
        return sent.size() > before ? sent.back() : Json();
    }

    void initialise (const char* client = "some-client")
    {
        ask (R"({"jsonrpc":"2.0","id":0,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":")"
             + std::string (client) + R"(","version":"1"}}})");
    }

    static std::string modern (const std::string& method, const std::string& params = "", const std::string& version = "2026-07-28")
    {
        return R"({"jsonrpc":"2.0","id":"a","method":")" + method + R"(","params":{)" + params + (params.empty() ? "" : ",")
                 + R"("_meta":{"io.modelcontextprotocol/protocolVersion":")" + version
                 + R"(","io.modelcontextprotocol/clientInfo":{"name":"new client","version":"1"},"io.modelcontextprotocol/clientCapabilities":{}}}})";
    }
};
}

TEST_CASE ("clients that introduce themselves are served", "[mcp]")
{
    Client c;
    CHECK (c.ask (R"({"jsonrpc":"2.0","id":1,"method":"tools/list"})")["error"]["code"] == -32602);

    const auto reply = c.ask (R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","capabilities":{},"clientInfo":{"name":"x","version":"1"}}})");
    CHECK (reply["id"] == 1);
    CHECK (reply["result"]["protocolVersion"] == "2025-06-18");
    CHECK (reply["result"]["capabilities"].contains ("tools"));
    CHECK (reply["result"]["serverInfo"]["name"] == "ainativedaw");

    CHECK (c.ask (R"({"jsonrpc":"2.0","method":"notifications/initialized"})").is_null());
    CHECK (c.ask (R"({"jsonrpc":"2.0","id":2,"method":"ping"})")["result"].empty());

    const auto list = c.ask (R"({"jsonrpc":"2.0","id":3,"method":"tools/list"})")["result"];
    CHECK (list["tools"].size() == 4);
    CHECK (! list.contains ("ttlMs"));

    // Unknown versions, older or newer, get the latest that has this handshake.
    CHECK (c.ask (R"({"jsonrpc":"2.0","id":4,"method":"initialize","params":{"protocolVersion":"2024-11-05"}})")["result"]["protocolVersion"] == "2025-11-25");
}

TEST_CASE ("clients that describe every request are served without a handshake", "[mcp]")
{
    Client c;
    const auto found = c.ask (Client::modern ("server/discover"))["result"];
    CHECK (found["resultType"] == "complete");
    CHECK (found["supportedVersions"][0] == "2026-07-28");
    CHECK (found["_meta"]["io.modelcontextprotocol/serverInfo"]["name"] == "ainativedaw");
    CHECK (found["ttlMs"] >= 0);
    CHECK (found["cacheScope"] == "public");

    const auto list = c.ask (Client::modern ("tools/list"))["result"];
    CHECK (list["tools"] == toolDefinitions());
    CHECK (list["resultType"] == "complete");
    CHECK (list.contains ("ttlMs"));

    const auto error = c.ask (Client::modern ("tools/list", "", "1900-01-01"))["error"];
    CHECK (error["code"] == -32022);
    CHECK (error["data"]["requested"] == "1900-01-01");
    CHECK (error["data"]["supported"].size() == 3);

    CHECK (c.ask (Client::modern ("ping"))["error"]["code"] == -32601);
    CHECK (c.ask (R"({"jsonrpc":"2.0","id":1,"method":"tools/list","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28"}}})")["error"]["code"] == -32602);

    c.ask (Client::modern ("tools/call", R"("name":"read","arguments":{"q":"song"})"));
    REQUIRE (c.tools.calls.size() == 1);
    CHECK (c.tools.calls[0].first.client == "new-client");
    c.tools.calls[0].second ({ "r1" });
    CHECK (c.sent.back()["id"] == "a");
    CHECK (c.sent.back()["result"]["resultType"] == "complete");
    CHECK (c.sent.back()["result"]["content"][0]["text"] == "r1");
}

TEST_CASE ("a client can't pass for the user", "[mcp]")
{
    for (auto [given, expected] : { std::pair ("User", "agent"), std::pair ("", "agent"), std::pair ("a b: c", "a-b--c") })
    {
        Client c;
        c.initialise (given);
        c.ask (R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"read","arguments":{"q":"song"}}})");
        CHECK (c.tools.calls.at (0).first.client == expected);
    }
}

TEST_CASE ("malformed messages get an error and do no harm", "[mcp]")
{
    Client c;
    c.initialise();
    const auto codeFor = [&] (const std::string& m) { return c.ask (m)["error"]["code"].get<int>(); };

    CHECK (codeFor ("{") == -32700);
    CHECK (codeFor ("\xff\xfe") == -32700);
    CHECK (codeFor (std::string (500000, '[')) == -32700);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":"ping","params":)" + std::string (1000, '[') + std::string (1000, ']') + "}") == -32700);
    CHECK (codeFor ("[]") == -32600);
    CHECK (codeFor ("3") == -32600);
    CHECK (codeFor (R"({"id":1,"method":"ping"})") == -32600);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":null,"method":"ping"})") == -32600);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":7})") == -32600);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":"nope"})") == -32601);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":"tools/call"})") == -32602);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"listen"}})") == -32602);
    CHECK (codeFor (R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"read","arguments":[]}})") == -32602);
    CHECK (c.ask (R"({"jsonrpc":"2.0","id":1,"result":{}})").is_null());
    CHECK (c.ask (R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":{}}})").is_null());

    // Mistakes a model can put right are results, which it gets to see.
    const auto wrong = [&] (const std::string& tool, const std::string& arguments)
    {
        const auto result = c.ask (R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":")" + tool + R"(","arguments":)" + arguments + "}}")["result"];
        CHECK (result["isError"] == true);
        return result["content"][0]["text"].get<std::string>();
    };

    CHECK (wrong ("edit", "{}") == "error: edit needs script; it takes script, label, mode, base");
    CHECK (wrong ("edit", R"({"script":"x","label":"x","mode":"force"})") == R"(error: edit mode must be one of ["apply","check","propose"])");
    CHECK (wrong ("read", R"({"q":1})") == "error: read q must be text");
    CHECK (wrong ("read", R"({"wait":1e300})") == "error: read wait must be a whole number from 0 to 25");
    CHECK (wrong ("read", R"({"query":"song"})") == "error: read has no argument 'query'; it takes q, since, wait, max");
    CHECK (c.tools.calls.empty());
}

TEST_CASE ("cancelled and abandoned calls are not answered", "[mcp]")
{
    Client c;
    c.initialise();
    const auto call = [&] (int id) { c.ask (R"({"jsonrpc":"2.0","id":)" + std::to_string (id) + R"(,"method":"tools/call","params":{"name":"read","arguments":{"q":"song"}}})"); };
    call (1);
    call (2);
    call (2);
    CHECK (c.sent.back()["error"]["code"] == -32600);       // the id is in use
    REQUIRE (c.tools.calls.size() == 2);

    c.ask (R"({"jsonrpc":"2.0","method":"notifications/cancelled","params":{"requestId":1}})");
    CHECK (*c.tools.calls[0].first.isCancelled);
    const auto before = c.sent.size();
    c.tools.calls[0].second ({ "late" });
    CHECK (c.sent.size() == before);
    CHECK (c.protocol->callsInProgress() == 1);

    c.protocol = nullptr;
    CHECK (*c.tools.calls[1].first.isCancelled);
    c.tools.calls[1].second ({ "later still" });
    CHECK (c.sent.size() == before);
}

TEST_CASE ("lines are found however the bytes arrive", "[mcp]")
{
    std::vector<std::string> lines;
    int tooLong = 0;
    LineReader reader;
    reader.onLine = [&] (std::string_view l) { lines.emplace_back (l); };
    reader.onTooLong = [&] { ++tooLong; };

    for (const char c : std::string ("one\ntwo\r\n\n  \nthree")) reader.push ({ &c, 1 });
    CHECK (lines == std::vector<std::string> { "one", "two\r" });
    reader.finish();
    CHECK (lines.back() == "three");

    for (int i = 0; i < 40; ++i) reader.push (std::string (100000, 'x'));
    reader.push ("\nfour\n");
    CHECK (tooLong == 1);
    CHECK (lines.back() == "four");
}
