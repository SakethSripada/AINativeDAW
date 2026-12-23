#pragma once

#include "commands/Session.h"
#include "engine/FileWorker.h"
#include "engine/ProjectFile.h"
#include "engine/Transport.h"

namespace daw::app
{
/** The open project with its file. */
class Document
{
public:
    /** Where a project comes from. */
    struct Origin
    {
        juce::File file;                    // what saving writes to; none asks where
        juce::String name { "Untitled" };   // until there is a file
        bool isUnsaved = false;             // holds work that isn't in the file, though nothing was changed yet
        juce::ValueTree history {};         // from the file
    };

    /** Revisions continue from the document that this one replaces. */
    explicit Document (te::Engine&, int firstRevision = 0);
    Document (std::unique_ptr<Project>, Origin, int firstRevision = 0);
    ~Document();

    commands::Session& session()            { return *content; }
    Transport& transport()                  { return *playback; }

    const juce::File& file() const          { return origin.file; }
    juce::String name() const               { return origin.file == juce::File() ? origin.name : origin.file.getFileNameWithoutExtension(); }
    bool hasChanges() const                 { return content->revision() != savedRevision; }

    /** The project as it is now, with its history. */
    projectfile::Snapshot snapshot() const;

    /** The project as it is now is written on the worker, after a backup of what the file held.
        Editing goes on meanwhile. The callback gets a warning if there is something to say about
        a save that worked. It doesn't come if the document is gone by then. */
    void save (const juce::File&, FileWorker&, std::function<void (Result<juce::String> warning)> done);

private:
    Origin origin;
    std::unique_ptr<commands::Session> content;
    std::unique_ptr<Transport> playback;
    std::optional<int> savedRevision;

    void setFile (const juce::File&);

    JUCE_DECLARE_WEAK_REFERENCEABLE (Document)
};
}
