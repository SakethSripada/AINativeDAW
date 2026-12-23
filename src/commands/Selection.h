#pragma once

#include "model/Project.h"

namespace daw::commands
{
/** The objects of one kind that match a filter: select (p, "tracks", "name~'hat', vol>-6").

    Conditions compare any property with =, !=, <, >, <= or >=, and ~ means "contains".
    The kinds are tracks, patterns, clips and devices. */
Result<std::vector<Ref>> select (const Project&, const std::string& kind, const std::string& filter);
}
