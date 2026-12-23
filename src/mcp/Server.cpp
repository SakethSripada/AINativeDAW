#include "Server.h"
#include "mcp/MessageThreadQueue.h"
#include "mcp/protocol/MessageStream.h"
#include <map>
#include <mutex>
#include <thread>

namespace daw::mcp
{
namespace
{
/** One client. Network thread only. */
struct Client
{
    Client (LocalSocket socket, ToolHandler& tools, std::function<void (const std::string&)> onNamed, std::function<void()> onClosed)
        : stream (std::make_shared<MessageStream> (std::move (socket))),
          protocol (tools, [this] (std::string message) { stream->send (std::move (message)); applyLimit(); })
    {
        stream->start ({ [this, named = std::move (onNamed)] (std::string_view message)
                         {
                             protocol.receive (message);
                             if (name != protocol.client()) named (name = protocol.client());
                             applyLimit();
                         },
                         [this] { protocol.rejectTooLong(); },
                         std::move (onClosed),
                         [this] { applyLimit(); } });
    }

    ~Client()               { stream->close(); }

    std::shared_ptr<MessageStream> stream;
    Protocol protocol;
    std::string name;

    void applyLimit()       { stream->setPaused (protocol.callsInProgress() + stream->unsentMessages() >= Server::maxUnanswered); }
};
}

struct Server::Network
{
    explicit Network (ToolHandler& tools) : queue (std::make_shared<MessageThreadQueue> (tools)) {}

    ~Network()
    {
        queue->close();
        queue->network.stop();
        if (thread.joinable()) thread.join();       // brief: nothing on it ever waits
    }

    std::shared_ptr<MessageThreadQueue> queue;
    std::unique_ptr<LocalListener> listener;
    std::map<int, Client> clients;
    std::map<int, std::string> names;               // of the clients, for other threads
    std::mutex namesLock;
    int lastNumber = 0;
    std::thread thread;

    void add (LocalSocket socket)
    {
        if (clients.size() >= maxClients) return;       // which closes it

        const auto number = ++lastNumber;
        setName (number, "agent");
        clients.try_emplace (number, std::move (socket), *queue, [this, number] (const std::string& name) { setName (number, name); }, [this, number]
        {
            // Not from inside the client's own callback.
            asio::post (queue->network, [this, number]
            {
                clients.erase (number);
                const std::scoped_lock lock (namesLock);
                names.erase (number);
            });
        });
    }

    void setName (int number, const std::string& name)
    {
        const std::scoped_lock lock (namesLock);
        names[number] = name;
    }

    void run()
    {
        const auto keepRunning = asio::make_work_guard (queue->network);

        while (! queue->network.stopped())
        {
            try                             { queue->network.run(); }
            catch (const std::exception&)   {}      // a failure for one client is no reason to stop serving the rest
        }
    }
};

Server::Server (ToolHandler& tools) : network (std::make_unique<Network> (tools)) {}
Server::~Server() = default;

std::vector<std::string> Server::clients() const
{
    std::vector<std::string> result;
    const std::scoped_lock lock (network->namesLock);
    for (auto& [number, name] : network->names) result.push_back (name);
    return result;
}

Status Server::start (std::string address)
{
    if (network->listener != nullptr) return Error { "already started" };
    if (address.empty()) address = defaultAddress();

    auto listener = LocalListener::open (address, network->queue->network, [n = network.get()] (LocalSocket socket) { n->add (std::move (socket)); });
    if (! listener) return listener.error();
    network->listener = std::move (*listener);
    network->thread = std::thread ([n = network.get()] { n->run(); });
    return Ok {};
}
}
