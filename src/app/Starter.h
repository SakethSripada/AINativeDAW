#pragma once

#include "commands/Session.h"

namespace daw::app
{
/** What the first window opens on: a group of drums and an 808 with an empty bar of steps,
    so that the first click makes a beat. */
void addStarterTracks (commands::Session&);
}
