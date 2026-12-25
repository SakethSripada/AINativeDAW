#pragma once

#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Where plugins are looked for, and those that aren't used, each with the reason and a way to try it again. */
juce::PopupMenu pluginSearchMenu (Workspace&);
void showPluginSearchMenu (Workspace&);

/** How far the search for plugins is and what it examines, or nothing when it isn't running. */
juce::String pluginStatus (Workspace&);
}
