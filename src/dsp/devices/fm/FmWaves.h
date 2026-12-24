#pragma once

#include "dsp/synth/Wavetable.h"
#include <array>
#include <string_view>

namespace daw::dsp::fm
{
/** Projects save places in this list, so add only at the end. */
inline constexpr std::array<std::string_view, 16> waveNames {
    "Sine", "Half sine", "Folded sine", "Quarter sine", "Double sine", "Triangle", "Soft square", "Square",
    "Soft saw", "Saw", "Pulse", "Octaves", "Odd pair", "Drawbars", "Vowel", "Noise" };

namespace wave
{
constexpr int sine = 0, noise = (int) waveNames.size() - 1;
}

/** One frame for each waveform but noise. Built when it is first asked for, which isn't for the audio thread. */
const Wavetable& waves();
}
