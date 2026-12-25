#pragma once

#include "engine/ProjectFile.h"
#include <array>

namespace daw
{
/** Projects to start from: those that come with the application, and the user's own, which are project files in a
    folder. A project that is made from one has no file yet. Message thread. */
class Templates
{
public:
    explicit Templates (juce::File f) : folder (std::move (f)) {}

    /** The application's, then the user's. */
    std::array<juce::StringArray, 2> names() const;

    Result<std::unique_ptr<Project>> create (te::Engine&, const juce::String& name) const;

    /** The demo song, made anew from its script. */
    static Result<std::unique_ptr<Project>> createDemo (te::Engine&);

    /** Keeps the project with what is in it. One of the user's with this name is replaced only if that was agreed to. */
    Status save (const projectfile::Snapshot&, const juce::String& name, bool mayReplace) const;
    bool isUsers (const juce::String& name) const       { return fileFor (name).existsAsFile(); }

private:
    const juce::File folder;

    /** One that was saved under the earlier extension keeps it. */
    juce::File fileFor (const juce::String& name) const
    {
        const auto file = folder.getChildFile (name + projectfile::extension), earlier = folder.getChildFile (name + ".song");
        return ! file.existsAsFile() && earlier.existsAsFile() ? earlier : file;
    }
};
}
