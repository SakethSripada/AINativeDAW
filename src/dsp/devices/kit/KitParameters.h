#pragma once

#include "dsp/devices/drum/DrumParameters.h"
#include <vector>

namespace daw::dsp::kit
{
/** A drum of the kit and the key it is on, which is where most kits have it (the General MIDI drum map). */
struct Pad
{
    std::string_view id, name;                  // "openHat", "Open hat"
    int key = 36;
    drum::Model model = drum::Model::kick;

    // Where its settings start, for a plain kit.
    float transpose = 0, length = 100, body = 50, noise = 50, brightness = 0, pan = 0, level = 0;
    int choke = 0;
};

inline constexpr Pad pads[]
{
    { "kick", "Kick", 36, drum::Model::kick },
    { "kick2", "Kick 2", 35, drum::Model::kick, -3, 160 },
    { "snare", "Snare", 38, drum::Model::snare },
    { "snare2", "Snare 2", 40, drum::Model::snare, 5, 60, 60, 45, 0, 0, -2 },
    { "rim", "Rim", 37, drum::Model::rim, 0, 100, 50, 50, 0, 0, -4 },
    { "clap", "Clap", 39, drum::Model::clap, 0, 100, 50, 50, 0, 0, -2 },
    { "hat", "Closed hat", 42, drum::Model::closedHat, 0, 80, 50, 50, 0, 12, -9, 1 },
    { "pedalHat", "Pedal hat", 44, drum::Model::closedHat, -2, 50, 50, 50, -20, 12, -12, 1 },
    { "openHat", "Open hat", 46, drum::Model::openHat, 0, 100, 50, 50, 0, 12, -10, 1 },
    { "lowTom", "Low tom", 41, drum::Model::tom, -5, 110, 50, 50, 0, 35, -3 },
    { "midTom", "Mid tom", 45, drum::Model::tom, 0, 100, 50, 50, 0, 0, -3 },
    { "highTom", "High tom", 48, drum::Model::tom, 5, 90, 50, 50, 0, -35, -3 },
    { "crash", "Crash", 49, drum::Model::openHat, -3, 380, 30, 80, 10, -30, -10 },
    { "ride", "Ride", 51, drum::Model::openHat, 3, 260, 60, 15, -10, 30, -14 },
    { "shaker", "Shaker", 54, drum::Model::closedHat, 0, 70, 0, 80, -20, -25, -10 },
    { "cowbell", "Cowbell", 56, drum::Model::cowbell, 0, 100, 50, 50, 0, 20, -8 },
    { "bongo", "Bongo", 60, drum::Model::perc, 7, 60, 50, 50, 0, -20, -6 },
    { "highConga", "High conga", 63, drum::Model::perc, 0, 100, 50, 50, 0, 20, -5 },
    { "lowConga", "Low conga", 64, drum::Model::perc, -5, 130, 50, 50, 0, 30, -5 },
    { "clave", "Clave", 75, drum::Model::rim, 9, 130, 60, 0, 0, -15, -8 }
};

inline constexpr std::size_t numPads = std::size (pads);

/** Others that a kit from elsewhere may be played with go to the drum that is nearest. */
int padForKey (int key);                        // -1 for none

/** Settings of each pad, in the order of the table. All but the last are those of a single drum. */
enum PadParameter : std::size_t { model, transpose, length, snap, body, noise, brightness, drive, pan, level, choke, numPerPad };

constexpr std::size_t of (std::size_t pad, PadParameter p)      { return pad * numPerPad + p; }

/** Of all pads together. */
enum Parameter : std::size_t { velocity = numPads * numPerPad, variation, width, tune, out, numParameters };

const std::vector<ParameterInfo>& parameterTable();
}
