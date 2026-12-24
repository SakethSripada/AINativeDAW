#pragma once

#include "commands/Transaction.h"

namespace daw::commands
{
/** The track, group or master whose chain a device is in. */
Ref channelOf (const Project&, const te::Plugin&);

/** True for note effects, such as an arpeggiator. */
bool changesNotes (const te::Plugin&);

/** Fails if a track can hear itself through groups, sends, sidechains and followers. Call it after a change
    to any of them; the failure takes the change back. */
Status checkForLoops (const Project&);

/** Puts a device into a chain and checks that it makes sense there. Note effects are first in a chain,
    so one goes no further back than the last of them, and other devices no further forward. */
Status insertDevice (Transaction&, te::Plugin&, Ref channel, int index);
}
