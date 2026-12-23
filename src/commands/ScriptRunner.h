#pragma once

#include "commands/Registry.h"
#include <chrono>

namespace daw::commands
{
/** When to give up between two statements, if ever. */
using Deadline = std::optional<std::chrono::steady_clock::time_point>;

/** Finds every problem that can be found without running the script. */
Status checkScript (const Project&, const std::vector<script::Statement>&, Deadline = {});

/** Runs the statements in order, stopping at the first that fails. */
Status runScript (Transaction&, const std::vector<script::Statement>&, Bindings&, Deadline = {});
}
