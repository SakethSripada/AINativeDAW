#pragma once

#include "ui/theme/Theme.h"
#include <array>

namespace daw::ui
{
/** The fills made from a track's color. Worked out once per color, not while painting. */
struct TrackColors
{
    juce::Colour base, hover, selected, tint;
    juce::Colour body, bodySelected;            // of a clip, below its band
    juce::Colour mark, markSelected;            // notes and waveforms on it
    std::array<juce::Colour, 9> velocity;       // quietest first

    static const TrackColors& of (juce::Colour base);
    juce::Colour forVelocity (int value) const  { return velocity[(std::size_t) juce::jlimit (0, 8, value / 14)]; }
};

struct PaletteColor { const char* name; juce::Colour color; };

/** Track colors in the order that new tracks take them. */
const std::array<PaletteColor, 12>& trackPalette();

/** The color of a track that hasn't been given one. */
juce::Colour defaultTrackColor (int trackNumber);
}
