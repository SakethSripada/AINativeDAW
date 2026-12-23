#pragma once

#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The menu of a track, wherever it is shown. Each view renames in its own place. */
void showTrackMenu (Workspace&, int track, std::function<void()> rename);

/** Every value of a channel and its devices that can be automated. Choosing one opens its lane. */
juce::PopupMenu automationMenu (Workspace&, int channel);

/** What the track is recorded from. */
void showSourceMenu (Workspace&, int track);
}
