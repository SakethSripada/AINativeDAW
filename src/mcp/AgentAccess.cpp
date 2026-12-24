#include "AgentAccess.h"

namespace daw::mcp
{
AgentAccess::~AgentAccess() = default;

Status AgentAccess::start (std::string address)
{
    auto next = std::make_unique<Server> (static_cast<ToolHandler&> (*this));
    if (auto status = next->start (std::move (address)); ! status) return status;
    server = std::move (next);
    return Ok {};
}

void AgentAccess::open (commands::Session& session, Transport& transport)
{
    close();
    project = std::make_unique<OpenProject> (session, transport, exports);
    project->proposals.setPermission (permission);
    project->proposals.setSampleFolders (sampleFolders);
    project->proposals.setExportFolders (exportFolders);
    project->tools.setSounds (sounds);
}

void AgentAccess::close()                   { project.reset(); }

void AgentAccess::setPermission (ai::Permission p)
{
    permission = p;
    if (project != nullptr) project->proposals.setPermission (p);
}

void AgentAccess::setSampleFolders (std::vector<juce::File> folders)
{
    sampleFolders = std::move (folders);
    if (project != nullptr) project->proposals.setSampleFolders (sampleFolders);
}

void AgentAccess::setExportFolders (std::vector<juce::File> folders)
{
    exportFolders = std::move (folders);
    exports.setFolders (exportFolders);
    if (project != nullptr) project->proposals.setExportFolders (exportFolders);
}

void AgentAccess::setSounds (const library::SoundLibrary* s)
{
    sounds = s;
    if (project != nullptr) project->tools.setSounds (s);
}

void AgentAccess::call (ToolCall c, Reply reply)
{
    if (project != nullptr) project->tools.call (std::move (c), std::move (reply));
    else                    reply ({ "error: no project is open", true });
}
}
