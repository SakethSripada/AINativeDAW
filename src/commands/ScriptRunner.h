#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
/** Finds every problem that can be found without running the script. */
Status checkScript (const Project&, const std::vector<script::Statement>&);

/** Runs the statements in order, stopping at the first that fails. */
Status runScript (Transaction&, const std::vector<script::Statement>&, Bindings&);
}
