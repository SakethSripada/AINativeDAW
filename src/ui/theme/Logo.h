#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace daw::ui
{
/** The mark of the brand: two halves of a disc that have slipped. `area` is what it fills, as in docs/images/logo-dark.svg. */
void drawLogo (juce::Graphics&, juce::Rectangle<float> area);
}
