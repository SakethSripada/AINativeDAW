#pragma once

#include "ui/support/WindowServices.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Every instrument, effect and plugin to add, those of the song to open, and where plugins come from.
    An instrument gets a track of its own, and an effect goes on the current track. The services open the
    picker, and have to live as long as the menu is open. */
juce::PopupMenu pluginsMenu (Workspace&, WindowServices&);
}
