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
    AgentAccess() = default;
    ~AgentAccess() override;

    /** Listens at the usual address if none is given. Fails if another copy of the application is
        already listening there. */
    Status start (std::string address = {});

    /** The session must outlive this or the next call to close or open. */
    void open (commands::Session&);
    void close();

    /** Null when no project is open. */
    ai::Proposals* proposals()              { return project != nullptr ? &project->proposals : nullptr; }

    // The user's settings, which apply to every project.
    void setPermission (ai::Permission);
    void setSampleFolders (std::vector<juce::File>);

    /** What agents can search, as far as it is in those folders. Must outlive this. */
    void setSounds (const library::SoundLibrary*);

private:
    struct OpenProject
    {
        explicit OpenProject (commands::Session& s) : proposals (s), playback (s.project()), tools (s, proposals, playback) {}

        ai::Proposals proposals;
        TransportPlayback playback;
        Tools tools;
    };

    ai::Permission permission = ai::Permission::applyDirectly;
    std::vector<juce::File> sampleFolders;
    const library::SoundLibrary* sounds = nullptr;
    std::unique_ptr<OpenProject> project;
    std::unique_ptr<Server> server;         // after the project, so that clients go first

    void call (ToolCall, Reply) override;
};
}
