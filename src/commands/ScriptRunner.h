#pragma once

#include "commands/Registry.h"
#include <chrono>

namespace daw::commands
{
/** Finds every problem that can be found without running the script. */
Status checkScript (const Project&, const std::vector<script::Statement>&);

/** Runs the statements in order, stopping at the first that fails or that starts after the time limit. */
Status runScript (Transaction&, const std::vector<script::Statement>&, Bindings&, std::optional<std::chrono::milliseconds> timeLimit = {});
}
