#pragma once

#include "ui/support/Pane.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Opens a searchable list of the built-in devices and installed plugins beside a part of the window. The chosen one
    is added to the channel, behind the device `after`. The keyboard goes back to the pane afterwards. */
void showDevicePicker (Workspace&, juce::Component& window, juce::Rectangle<int> beside, int channel, int after, Pane* openedFrom);
}
