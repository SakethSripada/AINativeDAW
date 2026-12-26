#pragma once

#include <tracktion_engine/tracktion_engine.h>

namespace daw::metronome
{
/** The click on a beat: a short note, higher on the first beat of a bar, whose highest sample is `peak`. */
juce::AudioBuffer<float> makeClick (bool isFirstOfBar, double sampleRate);

inline constexpr float peak = 0.42f;

/** How loud the clicks are, for every project: -18, -12 and -8 dB at their highest. */
enum class Volume { quiet, normal, loud };

Volume volume (tracktion::Engine&);
void setVolume (tracktion::Edit&, Volume);

/** Gives an edit the chosen volume. */
void applyVolume (tracktion::Edit&);
}
