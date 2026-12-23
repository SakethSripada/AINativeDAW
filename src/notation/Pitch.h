#pragma once

#include "base/Result.h"
#include <string>
#include <string_view>
#include <vector>

namespace daw::notation
{
/** Reads "F#3" or "Bb1". C4 is MIDI note 60. */
Result<int> parsePitch (std::string_view);
std::string printPitch (int midiNote);

/** Reads a chord symbol without its braces: "F#m9", "C/E" or "Dmaj7,o4".
    The root is in octave 3 unless ",o" gives another. */
Result<std::vector<int>> parseChord (std::string_view);
}
