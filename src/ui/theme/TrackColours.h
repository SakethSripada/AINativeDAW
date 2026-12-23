#pragma once

#include "ui/theme/Theme.h"
#include <array>

namespace daw::ui
{
/** The fills made from a track's colour. Worked out once per colour, not while painting. */
struct TrackColours
{
    juce::Colour base, hover, selected, tint;
    juce::Colour body, bodySelected;            // of a clip, below its band
    juce::Colour mark, markSelected;            // notes and waveforms on it
    std::array<juce::Colour, 9> velocity;       // quietest first

    static const TrackColours& of (juce::Colour base);
    juce::Colour forVelocity (int value) const  { return velocity[(std::size_t) juce::jlimit (0, 8, value / 14)]; }
};

struct PaletteColour { const char* name; juce::Colour colour; };

/** Track colours in the order that new tracks take them. */
const std::array<PaletteColour, 12>& trackPalette();

/** The colour of a track that hasn't been given one. */
juce::Colour defaultTrackColour (int trackNumber);
}
