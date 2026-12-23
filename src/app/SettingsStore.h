#pragma once

#include "ui/shell/SettingsPanel.h"

namespace daw::app
{
ui::Settings loadSettings (const juce::PropertiesFile&);
void saveSettings (juce::PropertiesFile&, const ui::Settings&);
}
