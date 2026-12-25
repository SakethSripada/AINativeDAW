#pragma once

#include "ui/theme/Icons.h"

namespace daw::ui
{
/** The switches of a track, which look the same in the song, the steps and the mixer. */

/** The light that says a track is on. A click on it mutes the track. It is dim while another track's solo keeps this one silent. */
void drawLamp (juce::Graphics&, juce::Rectangle<int> area, bool isOn, bool isSilenced, bool isHovered);

/** Hear only this one. */
void drawSoloSwitch (juce::Graphics&, juce::Rectangle<int> area, bool isOn, bool isHovered);

/** Ready to record. */
void drawRecordSwitch (juce::Graphics&, juce::Rectangle<int> area, bool isOn, bool isHovered);

/** Any other, as an icon that lights up. */
void drawIconSwitch (juce::Graphics&, juce::Rectangle<int> area, Icon, bool isOn, juce::Colour onColor, bool isHovered);
}
