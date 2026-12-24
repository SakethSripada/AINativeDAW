#pragma once

#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Where plugins are looked for, and those that aren't used, each with the reason and a way to try it again. */
void showPluginSearchMenu (Workspace&, juce::Component& beside);
}
