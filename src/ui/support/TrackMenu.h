#pragma once

#include "ui/support/Workspace.h"

namespace daw::ui
{
/** The menu of a track, or of all that are selected if it is one of them, wherever it is shown.
    Each view renames in its own place. */
juce::PopupMenu trackMenu (Workspace&, int track, std::function<void()> rename);
void showTrackMenu (Workspace&, int track, std::function<void()> rename);

/** Adds every color of the palette to click on, with a ring around the one that is used now. */
void addSwatches (juce::PopupMenu&, std::optional<juce::Colour> current, std::function<void (juce::Colour)> choose);
/** Asks for another name of a track, in a box at the pointer or in the middle of `owner`. */
void askForTrackName (Workspace&, juce::Component& owner, int track);

/** Every value of a channel and its devices that can be automated. Choosing one opens its lane. */
juce::PopupMenu automationMenu (Workspace&, int channel);

/** What the track is recorded from. */
void showSourceMenu (Workspace&, int track);
}
