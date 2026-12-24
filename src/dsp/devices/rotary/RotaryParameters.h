#pragma once

#include "dsp/devices/CommonParameters.h"
#include <array>

namespace daw::dsp::rotary
{
enum Parameter : std::size_t
{
    speed, wheel, hornSlow, hornFast, hornRise, drumSlow, drumFast, drumRise,
    drive, balance, distance, width, room, highCut,
    mix, output, bypass,
    numParameters
};

enum class Speed { slow, fast, brake };

inline constexpr std::string_view speedNames[] { "Slow", "Fast", "Brake" };
inline constexpr float highCutOff = 20000;

inline constexpr std::array<ParameterInfo, numParameters> table
{{
    common::choice ("speed", "Speed", speedNames, 0, "How fast horn and drum turn. They take their time to change, the drum much longer than the horn."),
    common::toggle ("wheel", "Wheel Switches", true, "Pushing the modulation wheel past its middle changes between slow and fast."),
    { "hornSlow", "Horn Slow", 0.1f, 3, 0.8f, Unit::hertz, Scale::logarithmic, {}, "Turns of the horn in a second when it is slow." },
    { "hornFast", "Horn Fast", 2, 12, 6.7f, Unit::hertz, Scale::logarithmic, {}, "Turns of the horn in a second when it is fast." },
    { "hornRise", "Horn Rise", 0.1f, 8, 1, Unit::seconds, Scale::logarithmic, {}, "How long the horn takes to nearly reach a new speed." },
    { "drumSlow", "Drum Slow", 0.1f, 3, 0.67f, Unit::hertz, Scale::logarithmic, {}, "Turns of the drum in a second when it is slow." },
    { "drumFast", "Drum Fast", 2, 12, 5.7f, Unit::hertz, Scale::logarithmic, {}, "Turns of the drum in a second when it is fast." },
    { "drumRise", "Drum Rise", 0.1f, 12, 4.5f, Unit::seconds, Scale::logarithmic, {}, "How long the drum takes to nearly reach a new speed." },
    { "drive", "Drive", 0, 36, 6, Unit::decibels, Scale::linear, {}, "Pushes the tube amplifier of the cabinet into a growl." },
    { "balance", "Balance", -100, 100, 0, Unit::percent, Scale::linear, {}, "More of the drum below 0, more of the horn above." },
    { "distance", "Distance", 0, 100, 40, Unit::percent, Scale::linear, {}, "Close microphones hear every turn pass by, distant ones a smoother swirl." },
    { "width", "Width", 0, 100, 70, Unit::percent, Scale::linear, {}, "How far the two microphones stand apart, from one place to opposite sides of the cabinet." },
    { "room", "Room", 0, 100, 40, Unit::percent, Scale::linear, {}, "What comes back from the cabinet and the walls." },
    { "highCut", "High Cut", 1500, highCutOff, 9000, Unit::hertz, Scale::logarithmic, {}, "Where the horn stops: about 7 kHz on the real one; off at 20 kHz." },
    common::mix, common::output, common::bypass
}};
}
