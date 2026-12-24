#pragma once

#include "commands/Session.h"

namespace daw::app
{
/** What the first window opens on: a group of drums without a clip, so that the first
    click in the steps makes one of eight bars that repeats the first. */
void addStarterTracks (commands::Session&);
}
