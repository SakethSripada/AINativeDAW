#include "Document.h"
#include "Starter.h"
#include "engine/Backups.h"
#include "engine/EngineHost.h"

namespace daw::app
{
namespace
{
std::unique_ptr<Project> createStarterProject (te::Engine& engine)
{
    commands::Session session (createProject (engine));
    addStarterTracks (session);

    // The starting point isn't something to undo, so its history is left behind.
    return openProject (engine, session.project().edit().state.createCopy());
}
}

Document::Document (te::Engine& engine, int firstRevision) : Document (createStarterProject (engine), Origin(), firstRevision) {}

Document::Document (std::unique_ptr<Project> project, Origin o, int firstRevision)
    : origin (std::move (o)), content (std::make_unique<commands::Session> (std::move (project), firstRevision)),
      playback (std::make_unique<Transport> (content->project()))
{
    setFile (origin.file);
    if (origin.history.isValid()) content->continueLog (commands::HistoryLog::fromState (origin.history));
    origin.history = {};
    if (! origin.isUnsaved) savedRevision = content->revision();
}

Document::~Document() = default;

/** Recordings go beside this file, so a recovered project has to name the original and not the copy. */
void Document::setFile (const juce::File& file)
{
    origin.file = file;
    content->project().edit().editFileRetriever = [file] { return file; };
}

projectfile::Snapshot Document::snapshot() const
{
    auto taken = projectfile::capture (content->project());
    taken.state = content->withoutTrial (taken.state);
    taken.history = content->log().toState();
    return taken;
}

void Document::save (const juce::File& file, FileWorker& worker, std::function<void (Result<juce::String>)> done)
{
    const auto warning = std::make_shared<juce::String>();

    worker.run ([snapshot = snapshot(), file, warning]
    {
        // A full disk that has no room for a backup may still have room for the project itself.
        if (const auto kept = backups::keep (file); ! kept) *warning = "Saved, but " + juce::String (kept.error().message);
        return projectfile::write (snapshot, file);
    },
    [self = juce::WeakReference (this), revision = content->revision(), file, warning, done = std::move (done)] (const Status& status)
    {
        if (self == nullptr) return;
        if (! status) return done (status.error());
        self->setFile (file);
        self->savedRevision = revision;
        done (*warning);
    });
}
}
