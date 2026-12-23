#pragma once

#include "base/Result.h"
#include "mcp/protocol/Json.h"

namespace daw::mcp
{
/** The tools in the form tools/list returns them. Every client sends this text to its model with
    each request, so it is short, and it names only what works. */
const Json& toolDefinitions();

/** Checks the arguments of a call against the tool's schema. */
Status checkArguments (const Json& tool, const Json& arguments);

/** The script in the edit tool's description, for the test that runs it. */
extern const char* const editExample;
}
