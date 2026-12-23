#pragma once

#include "ui/support/Workspace.h"

namespace daw::ui
{
/** Opens a searchable list of the built-in devices and installed plugins beside `owner`, or
    beside a part of it. The chosen one is added to the channel, behind the device `after`. */
void showDevicePicker (Workspace&, juce::Component& owner, juce::Rectangle<int> beside, int channel, int after = 0);
}
