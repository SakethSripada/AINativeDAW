#pragma once

#include "ai/Proposals.h"
#include "mcp/AgentExports.h"
#include "mcp/Playback.h"

namespace daw::mcp
{
/** The calls of the act tool: things that aren't edits of the project, written like a script. */
struct ActContext
{
    commands::Session& session;
    ai::Proposals& proposals;
    Playback& playback;
    AgentExports& exports;
    const std::string& client;
};

struct ActOutcome
{
    std::string replies;                // of the calls that worked, one per line
    std::string problem;                // why the first that didn't stopped the rest
};

ActOutcome runActs (const std::string& script, const ActContext&);
bool isActCommand (std::string_view name);
}
