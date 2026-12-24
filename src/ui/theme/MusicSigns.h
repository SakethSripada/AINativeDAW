#pragma once

#include <juce_graphics/juce_graphics.h>

/** Sharp, flat and natural, which the interface typeface doesn't have. They are laid out as characters that it does
    have and that no text of ours uses, then drawn in the place of those, so measuring and cutting need no rules of
    their own. */
namespace daw::ui::musicSigns
{
/** The text with a stand-in for each sign. */
juce::String withStandIns (const juce::String&);

/** Takes the stand-ins out of a line and returns the signs that belong there. `size` is that of the font. */
juce::Path extractFrom (juce::GlyphArrangement&, float size, float weight);
}
