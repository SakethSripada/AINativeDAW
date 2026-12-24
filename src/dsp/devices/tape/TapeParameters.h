#pragma once

#include "dsp/devices/CommonParameters.h"
#include <array>

namespace daw::dsp::tape
{
enum Parameter : std::size_t
{
    medium, speed, drive, bias, bump, wow, flutter, dropouts, hiss, crackle, rumble, noiseFades,
    lowCut, highCut, mix, output, bypass, numParameters
};

enum class Medium { reel, cassette, record };

using Values = std::array<float, numParameters>;

inline constexpr std::string_view mediumNames[] { "Reel", "Cassette", "Record" };
inline constexpr std::string_view speedNames[] { "30 ips", "15 ips", "7.5 ips", "3.75 ips", "1.875 ips" };
inline constexpr float lowCutOff = 20, highCutOff = 20000;

inline constexpr std::array<ParameterInfo, numParameters> table
{{
    common::choice ("medium", "Medium", mediumNames, 0,
                    "What the sound is kept on. Reel is the cleanest, Cassette wavers more, and Record turns once in 1.8 seconds and has a warmer distortion."),
    common::choice ("speed", "Speed", speedNames, 1,
                    "How fast the tape runs, in inches per second. Slower loses highs, saturates them sooner and hisses more. A record has only one."),
    { "drive", "Drive", -12, 24, 6, Unit::decibels, Scale::linear, {}, "How hard the sound is recorded. More rounds off peaks, lifts what is quiet and adds harmonics." },
    { "bias", "Bias", -100, 100, 0, Unit::percent, Scale::linear, {},
      "How the recorder is set. Below 0 quiet sound gets rough, brighter and quieter still, above 0 it is darker and cleaner." },
    { "bump", "Low Bump", 0, 100, 40, Unit::percent, Scale::linear, {}, "The lift in the lows that a playback head gives. It sits lower the slower the tape runs." },
    { "wow", "Wow", 0, 100, 10, Unit::percent, Scale::linear, {}, "Slow wavering of the pitch, up to a quarter of a semitone." },
    { "flutter", "Flutter", 0, 100, 10, Unit::percent, Scale::linear, {}, "Fast trembling of the pitch, which roughens held notes." },
    { "dropouts", "Dropouts", 0, 100, 0, Unit::percent, Scale::linear, {}, "Short moments in which the sound gets dull and quiet, as on worn tape." },
    { "hiss", "Hiss", 0, 100, 0, Unit::percent, Scale::linear, {}, "The noise of the tape or of the groove." },
    { "crackle", "Crackle", 0, 100, 0, Unit::percent, Scale::linear, {}, "Dust and scratches of a record. Some come round again with each turn." },
    { "rumble", "Rumble", 0, 100, 0, Unit::percent, Scale::linear, {}, "The low noise of a motor." },
    common::toggle ("noiseFades", "Noise Fades", true, "Lets the noises fade away when the sound stops. Off, they go on for ever."),
    { "lowCut", "Low Cut", lowCutOff, 1000, lowCutOff, Unit::hertz, Scale::logarithmic, {}, "Takes away lows, as small speakers do; off at 20 Hz." },
    { "highCut", "High Cut", 1000, highCutOff, highCutOff, Unit::hertz, Scale::logarithmic, {}, "Takes away highs, for old and worn sounds; off at 20 kHz." },
    common::mix,
    common::output,
    common::bypass
}};
}
