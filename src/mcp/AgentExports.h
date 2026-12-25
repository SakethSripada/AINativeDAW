#pragma once

#include "commands/Values.h"
#include "engine/Exporter.h"

namespace daw::mcp
{
/** Lets agents export into the folders that the user has opened for that, which are none at
    first. They can't replace files, and share the one export at a time with the user.

    Message thread only. */
class AgentExports
{
public:
    explicit AgentExports (Exporter& e) : exporter (e) {}

    void setFolders (std::vector<juce::File> f)         { folders = std::move (f); }

    struct Request
    {
        std::string file;                               // may be relative to the first folder
        std::optional<commands::BarRange> range;
        std::string files, ending, level;               // empty for the usual
        std::optional<int> bits, kbps;
        std::optional<double> rate;
    };

    Result<std::string> start (const Project&, const Request&);

    /** How the running export is doing, or how the last one ended. */
    std::string status() const;

private:
    Exporter& exporter;
    std::vector<juce::File> folders;
};
}
