#pragma once

#include "commands/Transaction.h"
#include "model/Clips.h"

/** Work on clips that several commands share. Each records what it changed. */
namespace daw::commands
{
inline constexpr std::string_view overDoc = "cut takes away what others on the track play below it; keep, which is usual, lets both play";

/** An audio clip may stop short of what was asked. */
void trimClip (Transaction&, const clips::Clip&, notation::Ticks start, notation::Ticks end);

/** Cuts a clip in two at a time inside it. Returns the second part. */
Result<ClipRef> splitClip (Transaction&, const clips::Clip&, notation::Ticks at);

/** Does what the argument `over` says with what these clips lie over: keep or cut. */
Status settleOver (Transaction&, const std::vector<ClipRef>&, const std::optional<std::string>& over);
}
