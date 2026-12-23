#pragma once

#include "commands/Script.h"
#include <set>

namespace daw::ai
{
/** The "## titles" of a script in order, with "" for lines above the first. Empty if it has no titles. */
std::vector<std::string> partsOf (const std::vector<script::Statement>&);

/** Adds the parts that name objects which the selected parts use. Fails if a part doesn't exist. */
Result<std::set<std::string>> withNeededParts (const std::vector<script::Statement>&, std::set<std::string> selected);
}
