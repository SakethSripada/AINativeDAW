#pragma once

#include "ui/controls/EmptyState.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Says why there is nothing to write on a track, with a button that chooses a sound if that is what it lacks. */
void showEmpty (EmptyState&, Workspace&, const TrackItem&);
}
