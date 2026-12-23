#include "mcp/MessageThreadQueue.h"
#include "mcp/Server.h"
#include "mcp/protocol/LocalSocket.h"
#include <catch2/catch_test_macros.hpp>
#include <future>
#include <juce_events/juce_events.h>
#include <thread>

using namespace daw::mcp;

namespace
{
/** Answers on the message thread, as the real tools do. */
struct Echo final : ToolHandler
{
    std::atomic<int> calls { 0 };

    void call (ToolCall c, Reply reply) override
    {
        CHECK (juce::MessageManager::existsAndIsCurrentThread());
        ++calls;
        reply ({ c.arguments["topic"] });
    }
};

struct Fixture
{
    juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("daw-mcp-" + juce::String::toHexString (juce::Random::getSystemRandom().nextInt()));
#ifdef _WIN32
    std::string address = "\\\\.\\pipe\\" + folder.getFileName().toStdString();
#else
    std::string address = folder.getChildFile ("mcp.sock").getFullPathName().toStdString();
#endif
    Echo tools;

    ~Fixture()      { folder.deleteRecursively(); }

    /** Runs work on another thread while this one handles messages, as the application's does. */
    template <class Work>
    auto away (Work work)
    {
        auto done = std::async (std::launch::async, [work = std::move (work)]() mutable
        {
            auto result = work();
            juce::MessageManager::callAsync ([] { juce::MessageManager::getInstance()->stopDispatchLoop(); });
            return result;
        });

        juce::MessageManager::getInstance()->runDispatchLoop();
        return done.get();
    }
};

struct TestClient
{
    asio::io_context context;
    LocalSocket socket;
    std::string received;

    explicit TestClient (const std::string& address) : socket (open (address, context)) {}

    static LocalSocket open (const std::string& address, asio::io_context& c)
    {
        auto s = connectTo (address, c);
        if (! s) throw std::runtime_error (s.error().message);
        return std::move (*s);
    }

    void send (const std::string& text)     { asio::write (socket, asio::buffer (text)); }

    std::string line()
    {
        const auto size = asio::read_until (socket, asio::dynamic_buffer (received), '\n');
        const auto result = received.substr (0, size - 1);
        received.erase (0, size);
        return result;
    }

    std::string help (int id, const std::string& topic = "x")
    {
        return R"({"jsonrpc":"2.0","id":)" + std::to_string (id) + R"(,"method":"tools/call","params":{"name":"help","arguments":{"topic":")" + topic
                 + R"("},"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}}})" + "\n";
    }
};
}

TEST_CASE_METHOD (Fixture, "calls are answered through the socket in order", "[mcp]")
{
    Server server (tools);
    REQUIRE (server.start (address));

    const auto ids = away ([&]
    {
        // More than may be unanswered, so some have to wait.
        TestClient client (address);
        std::string all;
        for (int i = 0; i < 200; ++i) all += client.help (i, std::to_string (i));
        std::thread writer ([&] { client.send (all); });
        std::vector<int> result;
        for (int i = 0; i < 200; ++i) result.push_back (Json::parse (client.line())["id"]);
        writer.join();
        return result;
    });

    CHECK (std::is_sorted (ids.begin(), ids.end()));
    CHECK (ids.size() == 200);
    CHECK (tools.calls == 200);
}

TEST_CASE_METHOD (Fixture, "bad input and sudden disconnects don't disturb other clients", "[mcp]")
{
    Server server (tools);
    REQUIRE (server.start (address));

    const auto replies = away ([&]
    {
        TestClient steady (address);

        for (int i = 0; i < 40; ++i)
        {
            TestClient rude (address);
            rude.send (rude.help (1) + "{\"half\": ");
        }

        TestClient noisy (address);
        std::thread writer ([&] { noisy.send (std::string (3 << 20, 'x') + "\n" + noisy.help (5)); });
        std::vector<std::string> result { noisy.line(), noisy.line() };
        writer.join();
        steady.send (steady.help (7, "still here"));
        result.push_back (steady.line());
        return result;
    });

    CHECK (replies[0].find ("larger than 1 MB") != std::string::npos);
    CHECK (Json::parse (replies[1])["id"] == 5);
    CHECK (replies[2].find ("still here") != std::string::npos);
}

TEST_CASE_METHOD (Fixture, "a busy message thread doesn't hold up the network, and calls give up", "[mcp]")
{
    Server server (tools);
    REQUIRE (server.start (address));

    // This thread doesn't handle messages meanwhile, as if a dialog had it.
    auto client = std::async (std::launch::async, [&]
    {
        TestClient c (address);
        c.send (R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})" "\n");
        c.line();
        c.send (c.help (2));
        const auto started = std::chrono::steady_clock::now();
        const auto line = c.line();
        return std::pair (line, std::chrono::steady_clock::now() - started);
    });

    const auto [line, took] = client.get();
    CHECK (line.find ("the DAW is busy") != std::string::npos);
    CHECK (took < std::chrono::seconds (13));

    away ([] { return 0; });
    CHECK (tools.calls == 0);       // it said that nothing was done, so nothing may be done later
}

TEST_CASE_METHOD (Fixture, "the server closes with calls still in the queue", "[mcp]")
{
    auto server = std::make_unique<Server> (tools);
    REQUIRE (server->start (address));

    std::async (std::launch::async, [&]
    {
        TestClient client (address);
        for (int i = 0; i < 20; ++i) client.send (client.help (i));
        std::this_thread::sleep_for (std::chrono::milliseconds (50));
        return 0;
    }).get();

    server = nullptr;
    away ([] { return 0; });
    CHECK (tools.calls == 0);

    Server again (tools);
    CHECK (again.start (address));
}

#ifndef _WIN32
#include <sys/stat.h>

TEST_CASE_METHOD (Fixture, "only the user can reach the socket", "[mcp]")
{
    {
        Server server (tools);
        REQUIRE (server.start (address));

        struct stat info {};
        REQUIRE (stat (address.c_str(), &info) == 0);
        CHECK ((info.st_mode & 0777) == 0600);
        REQUIRE (stat (folder.getFullPathName().toRawUTF8(), &info) == 0);
        CHECK ((info.st_mode & 0777) == 0700);

        Server second (tools);
        const auto status = second.start (address);
        REQUIRE (! status);
        CHECK (status.error().message.find ("already serving") != std::string::npos);
    }

    CHECK (! juce::File (address).exists());
    chmod (folder.getFullPathName().toRawUTF8(), 0755);
    Server server (tools);
    CHECK (! server.start (address));
}

TEST_CASE_METHOD (Fixture, "a socket left by a crash is replaced", "[mcp]")
{
    folder.createDirectory();
    chmod (folder.getFullPathName().toRawUTF8(), 0700);
    asio::io_context context;
    { asio::local::stream_protocol::acceptor crashed (context, address); }
    REQUIRE (juce::File (address).exists());

    Server server (tools);
    CHECK (server.start (address));
}
#endif
