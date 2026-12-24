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

/** What decides how many sidebands a waveform makes when it modulates another, with the overtones that are
    left at a level of the table: its highest one, how steep it can get beside a sine, and
    the root by which its overtones add sidebands. */
struct WaveReach { double highest = 1, steepness = 1, rootOfSteepness = 1; };
constexpr double sidebandPower = 0.4;                   // sidebands become more with this power of the depth
WaveReach waveReach (int wave, int level);

/** One frame for each waveform but noise. Built when it is first asked for, which isn't for the audio thread. */
const Wavetable& waves();
}
