#pragma once

#include "commands/Transaction.h"
#include "model/Clips.h"

namespace daw::commands
{
/** Moves clips to another track. A note clip takes its notes along if nothing else plays them. If clips that
    stay behind do, it gets its own copy of them, and the caller is told. */
Status moveToTrack (Transaction&, const std::vector<clips::Clip>&, TrackRef);
}
