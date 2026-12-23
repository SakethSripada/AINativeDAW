#pragma once

#include "commands/Session.h"
#include "engine/Transport.h"

namespace daw::app
{
/** The open project with its file. */
class Document
{
public:
    /** Revisions continue from the document that this one replaces. */
    explicit Document (te::Engine&, int firstRevision = 0);
    Document (std::unique_ptr<Project>, juce::File, int firstRevision = 0);
    ~Document();

    commands::Session& session()            { return *content; }
    Transport& transport()                  { return *playback; }

    const juce::File& file() const          { return location; }
    juce::String name() const               { return location == juce::File() ? juce::String ("Untitled") : location.getFileNameWithoutExtension(); }
    bool hasChanges() const                 { return content->revision() != savedRevision; }

    Status save (const juce::File&);

private:
    juce::File location;
    std::unique_ptr<commands::Session> content;
    std::unique_ptr<Transport> playback;
    int savedRevision = 0;
};
}
