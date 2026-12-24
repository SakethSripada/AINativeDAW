#pragma once

#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The menu of a track, wherever it is shown. Each view renames in its own place. */
void showTrackMenu (Workspace&, int track, std::function<void()> rename);

/** Of this track, or of all that are selected if it is one of them, as one step. */
void setTrackColor (Workspace&, int track, juce::Colour);

/** Asks for another name of a track, in a box at the pointer or in the middle of `owner`. */
void askForTrackName (Workspace&, juce::Component& owner, int track);

/** Every value of a channel and its devices that can be automated. Choosing one opens its lane. */
juce::PopupMenu automationMenu (Workspace&, int channel);

/** What the track is recorded from. */
void showSourceMenu (Workspace&, int track);
}
