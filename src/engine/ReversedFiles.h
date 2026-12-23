#pragma once

#include "engine/EngineHost.h"
#include "model/Project.h"

namespace daw
{
/** Lets a project that is only rendered play clips backwards. The engine turns files around
    itself, but only for projects that play. */
class ReversedFiles
{
public:
    /** Before the project is made from this state: its reversed clips get files of their own,
        which don't exist yet. */
    explicit ReversedFiles (juce::ValueTree state)      { redirect (std::move (state)); }

    /** Takes a while; for a worker. Rendering looks into the files as soon as it is prepared, so
        this has to come first. */
    Status write (te::Engine&, const std::atomic<bool>& isCancelled);

private:
    struct File { juce::File source; std::unique_ptr<juce::TemporaryFile> result; };
    std::vector<File> files;

    void redirect (juce::ValueTree);
};
}
