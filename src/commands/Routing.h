#pragma once

#include "commands/Transaction.h"

namespace daw::commands
{
/** The track, group or master whose chain a device is in. */
Ref channelOf (const Project&, const te::Plugin&);

/** Fails if a track can hear itself through groups, sends, sidechains and followers. Call it after a change
    to any of them; the failure takes the change back. */
Status checkForLoops (const Project&);

/** Puts a device into a chain and checks that it makes sense there. */
Status insertDevice (Transaction&, te::Plugin&, Ref channel, int index);
}
