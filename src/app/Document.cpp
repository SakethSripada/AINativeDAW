#include "Document.h"
#include "Starter.h"
#include "engine/EngineHost.h"
#include "engine/ProjectFile.h"

namespace daw::app
{
Document::Document (te::Engine& engine, int firstRevision) : Document (createProject (engine), {})
{
    addStarterTracks (*content);

    // The starting point isn't something to undo, so its history is left behind.
    content = std::make_unique<commands::Session> (openProject (engine, content->project().edit().state.createCopy()), firstRevision);
    playback = std::make_unique<Transport> (content->project());
    savedRevision = content->revision();
}

Document::Document (std::unique_ptr<Project> project, juce::File f, int firstRevision)
    : location (std::move (f)), content (std::make_unique<commands::Session> (std::move (project), firstRevision)),
      playback (std::make_unique<Transport> (content->project())), savedRevision (content->revision()) {}

Document::~Document() = default;

Status Document::save (const juce::File& f)
{
    if (auto status = projectfile::save (content->project(), f); ! status) return status;
    location = f;
    savedRevision = content->revision();
    return Ok {};
}
}
