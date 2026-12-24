#pragma once

#include "commands/Transaction.h"
#include "model/Clips.h"
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/** Work on clips that several commands share. Each records what it changed. */
namespace daw::commands
{
inline constexpr std::string_view automationDoc = "on takes along what the automation of their track does during them, and leaves it still where they were";
inline constexpr std::string_view overDoc = "cut takes away what others on the track play below it; keep, which is usual, lets both play";

/** An audio clip may stop short of what was asked. */
void trimClip (Transaction&, const clips::Clip&, notation::Ticks start, notation::Ticks end);

/** Cuts a clip in two at a time inside it. Returns the second part. */
Result<ClipRef> splitClip (Transaction&, const clips::Clip&, notation::Ticks at);

/** Makes the pattern of a note clip only as long as the clip, with the notes that play in it. No other
    clip may use the pattern. */
void cropPattern (Transaction&, int clip);

/** Moves, or copies `times` times end to end, what the automation of a track does while these clips play. They are
    given as they were before, and only those that stay on their track count. For a group that is also the
    automation of its tracks. `every` is the distance between copies. */
struct Shift { notation::Ticks distance = 0; bool isCopy = false; int times = 1; notation::Ticks every = 0; };
void takeAutomationAlong (Transaction&, const std::vector<clips::Clip>&, const Shift&);

/** Does what the argument `over` says with what these clips lie over: keep or cut. */
Status settleOver (Transaction&, const std::vector<ClipRef>&, const std::optional<std::string>& over);
}
