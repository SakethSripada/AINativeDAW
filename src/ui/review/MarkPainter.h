#pragma once

#include "ui/support/Marks.h"
#include <juce_graphics/juce_graphics.h>

/** How proposed changes look, the same in every view. Each kind has its own sign and line, so
    that colour isn't needed to tell them apart. */
namespace daw::ui
{
/** The outline: solid mint for added and changed, dashed grey for removed, and dotted for a change
    that isn't ticked. */
void drawMarkOutline (juce::Graphics&, juce::Rectangle<float>, Marks::Type, bool isChosen, float radius);

/** Thin diagonal lines, for what isn't there yet or won't be any more. */
void drawHatching (juce::Graphics&, juce::Rectangle<float>, juce::Colour);

inline constexpr float markTabSize = 11.0f;

/** The small tab with a plus, a triangle or a minus, at the top left of this area. */
void drawMarkTab (juce::Graphics&, juce::Rectangle<float>, Marks::Type);
}
