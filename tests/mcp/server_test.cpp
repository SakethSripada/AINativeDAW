#include "mcp/MessageThreadQueue.h"
#include "mcp/Server.h"
#include "mcp/protocol/LocalSocket.h"
#include "platform/MessageThread.h"
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>
#include <future>
#include <juce_events/juce_events.h>
#include <thread>

#ifndef _WIN32
 #include <fcntl.h>
 #include <sys/socket.h>
 #include <sys/stat.h>
 #include <sys/un.h>
#endif

using namespace daw::mcp;

namespace
{
/** Runs work on the message thread and waits for it. */
template <class Work>
auto onMessageThread (Work work)
{
    std::packaged_task<decltype (work())()> task (std::move (work));
    auto result = task.get_future();
    juce::MessageManager::callAsync ([&task] { task(); });
    return result.get();
}

/** Answers on the message thread, as the real tools do. */
struct Echo final : ToolHandler
{
    std::atomic<int> calls { 0 };
    std::atomic<bool> isAlwaysOnMessageThread { true };

    void call (ToolCall c, Reply reply) override
    {
        if (! juce::MessageManager::existsAndIsCurrentThread()) isAlwaysOnMessageThread = false;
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
    std::unique_ptr<Server> server;

    ~Fixture()
    {
        stop();
        CHECK (tools.isAlwaysOnMessageThread);
        folder.deleteRecursively();
    }

    /** Returns what went wrong. */
    std::string start (std::unique_ptr<Server>& s)
    {
        return onMessageThread ([&]
        {
            s = std::make_unique<Server> (tools);
            const auto status = s->start (address);
            return status ? std::string() : status.error().message;
        });
    }

    void stop()     { onMessageThread ([this] { server = nullptr; return true; }); }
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

    static std::string help (int id, const std::string& topic = "x")
    {
        return R"({"jsonrpc":"2.0","id":)" + std::to_string (id) + R"(,"method":"tools/call","params":{"name":"help","arguments":{"topic":")" + topic
                 + R"("},"_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientCapabilities":{}}}})" + "\n";
    }
};
}

TEST_CASE_METHOD (Fixture, "calls are answered through the socket in order", "[mcp]")
{
    REQUIRE (start (server) == "");
    TestClient client (address);

    // More than may be unanswered, so some have to wait.
    std::string all;
    for (int i = 0; i < 200; ++i) all += client.help (i, std::to_string (i));
    const auto writing = std::async (std::launch::async, [&] { client.send (all); });

    for (int i = 0; i < 200; ++i)
        REQUIRE (Json::parse (client.line())["id"] == i);

    CHECK (tools.calls == 200);
}

TEST_CASE_METHOD (Fixture, "bad input and sudden disconnects don't disturb other clients", "[mcp]")
{
    REQUIRE (start (server) == "");
    TestClient steady (address);
    const auto begun = std::chrono::steady_clock::now();

    for (int i = 0; i < 40; ++i)
    {
        TestClient rude (address);
        rude.send (rude.help (1) + "{\"half\": ");
    }

    // The server refuses more clients than it can hold, so wait for the rude ones to be gone.
    steady.send (steady.help (1));
    steady.line();
    CHECK (std::chrono::steady_clock::now() - begun < std::chrono::seconds (10));

    TestClient noisy (address);
    const auto writing = std::async (std::launch::async, [&] { noisy.send (std::string (3 << 20, 'x') + "\n" + noisy.help (5)); });
    CHECK (noisy.line().find ("larger than 1 MB") != std::string::npos);
    CHECK (Json::parse (noisy.line())["id"] == 5);

    steady.send (steady.help (7, "still here"));
    CHECK (steady.line().find ("still here") != std::string::npos);
}

TEST_CASE_METHOD (Fixture, "the server knows who is connected", "[mcp]")
{
    REQUIRE (start (server) == "");

    const auto becomes = [this] (const std::vector<std::string>& expected)
    {
        for (int i = 0; i < 200; ++i, std::this_thread::sleep_for (std::chrono::milliseconds (10)))
            if (onMessageThread ([this] { return server->clients(); }) == expected) return true;
        return false;
    };

    CHECK (becomes ({}));

    {
        TestClient client (address);
        CHECK (becomes ({ "agent" }));
        client.send (R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"clientInfo":{"name":"claude-code"}}})" "\n");
        CHECK (becomes ({ "claude-code" }));
    }

    CHECK (becomes ({}));
}

TEST_CASE_METHOD (Fixture, "a busy message thread doesn't hold up the network, and calls give up", "[mcp]")
{
    REQUIRE (start (server) == "");
    std::promise<void> release;
    juce::MessageManager::callAsync ([until = release.get_future().share()] { until.wait(); });

    TestClient client (address);
    client.send (R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{}})" "\n");
    CHECK (Json::parse (client.line())["id"] == 1);
    client.send (client.help (2));
    CHECK (client.line().find ("the DAW is busy") != std::string::npos);
    release.set_value();

    // It said that nothing was done, so that must stay true.
    client.send (client.help (3, "later"));
    CHECK (client.line().find ("later") != std::string::npos);
    CHECK (tools.calls == 1);
}

TEST_CASE_METHOD (Fixture, "the server closes with calls still in the queue", "[mcp]")
{
    REQUIRE (start (server) == "");

    onMessageThread ([&]
    {
        TestClient client (address);
        for (int i = 0; i < 20; ++i) client.send (client.help (i));
        std::this_thread::sleep_for (std::chrono::milliseconds (50));
        server = nullptr;
        return true;
    });

    onMessageThread ([] { return true; });
    CHECK (tools.calls == 0);
    CHECK (start (server) == "");
}

#ifndef _WIN32

TEST_CASE_METHOD (Fixture, "only the user can reach the socket", "[mcp]")
{
    REQUIRE (start (server) == "");

    struct stat info {};
    REQUIRE (stat (address.c_str(), &info) == 0);
    CHECK ((info.st_mode & 0777) == 0600);
    REQUIRE (stat (folder.getFullPathName().toRawUTF8(), &info) == 0);
    CHECK ((info.st_mode & 0777) == 0700);

    std::unique_ptr<Server> second;
    CHECK (start (second).find ("already serving") != std::string::npos);
    onMessageThread ([&] { second = nullptr; return true; });
    TestClient stillThere (address);

    stop();
    CHECK (! juce::File (address).exists());
    chmod (folder.getFullPathName().toRawUTF8(), 0755);
    CHECK (start (server).find ("only you can open") != std::string::npos);
}

TEST_CASE_METHOD (Fixture, "programs that the application starts don't get its socket", "[mcp]")
{
    REQUIRE (start (server) == "");
    int listening = 0;

    // Not every system says which sockets listen, but all say where one is bound.
    for (int handle = 3; handle < 256; ++handle)
    {
        sockaddr_un bound {};
        socklen_t size = sizeof (bound);
        if (getsockname (handle, reinterpret_cast<sockaddr*> (&bound), &size) != 0 || bound.sun_family != AF_UNIX || address != bound.sun_path) continue;
        ++listening;
        CHECK ((fcntl (handle, F_GETFD) & FD_CLOEXEC) != 0);
    }

    CHECK (listening > 0);
}

TEST_CASE_METHOD (Fixture, "a socket left by a crash is replaced", "[mcp]")
{
    folder.createDirectory();
    chmod (folder.getFullPathName().toRawUTF8(), 0700);
    asio::io_context context;
    { asio::local::stream_protocol::acceptor crashed (context, address); }
    REQUIRE (juce::File (address).exists());
    CHECK (start (server) == "");
}
#endif

// The tests run beside the message loop, as clients do beside the application's.
int main (int argc, char* argv[])
{
    daw::MessageThread messageThread;
    std::atomic<int> result { 1 };

    std::thread tests ([&]
    {
        result = Catch::Session().run (argc, argv);
        juce::MessageManager::getInstance()->stopDispatchLoop();
    });

    messageThread.run();
    tests.join();
    return result;
}
