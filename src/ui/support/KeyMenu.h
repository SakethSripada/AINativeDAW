#pragma once

#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Adds a menu of the scales other than major and minor, on the root of the song's key. */
void addOtherScales (juce::PopupMenu&, Workspace&);
}
