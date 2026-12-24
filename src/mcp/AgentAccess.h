#pragma once

#include "mcp/Server.h"
#include "mcp/Tools.h"

namespace daw::mcp
{
/** Lets agents work on whichever project is open. Clients stay connected when it changes.

    Message thread only. */
class AgentAccess final : private ToolHandler
{
public:
    /** The exporter is the one the user's exports go through too. */
    explicit AgentAccess (Exporter& e) : exports (e) {}
    ~AgentAccess() override;

    /** Listens at the usual address if none is given. Fails if another copy of the application is
        already listening there. */
    Status start (std::string address = {});

    /** Disconnects everyone, and lets nobody connect until the next start. */
    void stop()                             { server.reset(); }

    /** What the clients that are connected call themselves. */
    std::vector<std::string> connected() const      { return server != nullptr ? server->clients() : std::vector<std::string>(); }

    /** The session and the transport must outlive this or the next call to close or open. */
    void open (commands::Session&, Transport&);
    void close();

    /** Null when no project is open. */
    ai::Proposals* proposals()              { return project != nullptr ? &project->proposals : nullptr; }

    // The user's settings, which apply to every project.
    void setPermission (ai::Permission);
    void setSampleFolders (std::vector<juce::File>);
    void setExportFolders (std::vector<juce::File>);

    /** What agents can search, as far as it is in those folders. Must outlive this. */
    void setSounds (const library::SoundLibrary*);

private:
    struct OpenProject
    {
        OpenProject (commands::Session& s, Transport& t, AgentExports& e) : proposals (s), playback (s.project(), t), tools (s, proposals, playback, e) {}

        ai::Proposals proposals;
        TransportPlayback playback;
        Tools tools;
    };

    ai::Permission permission = ai::Permission::applyDirectly;
    std::vector<juce::File> sampleFolders, exportFolders;
    const library::SoundLibrary* sounds = nullptr;
    AgentExports exports;
    std::unique_ptr<OpenProject> project;
    std::unique_ptr<Server> server;         // after the project, so that clients go first

    void call (ToolCall, Reply) override;
};
}
