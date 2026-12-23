#pragma once

#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The menu of a track, wherever it is shown. Each view renames in its own place. */
void showTrackMenu (Workspace&, int track, std::function<void()> rename);

/** What the track is recorded from. */
void showSourceMenu (Workspace&, int track);
}
