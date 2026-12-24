#pragma once

#include "dsp/devices/CommonParameters.h"

namespace daw::dsp
{
struct CharacterParameters
{
    enum Index
    {
        model, threshold, ratio, attack, release, autoRelease, color, sidechainLowCut, link, makeup, autoMakeup, mix, output, bypass, count
    };

    enum Model { optical, transistor, tube, bus, numModels };

    static constexpr std::string_view models[] { "Optical", "FET", "Variable Mu", "Bus" };
    static constexpr float lowCutOff = 20;

    static constexpr ParameterInfo table[]
    {
        common::choice ("model", "Model", models, optical,
                        "Optical turns down gently and lets go in two steps, as a lamp and a light cell do. FET is the fastest, and gets rougher the more it works. "
                        "Variable Mu presses harder the louder the sound is, with warm tubes. Bus holds a whole mix together and stays the cleanest."),
        { "threshold", "Threshold", -48, 0, -18, Unit::decibels, Scale::linear, {}, "The level above which the sound is turned down." },
        { "ratio", "Ratio", 1.5f, 20, 4, Unit::ratio, Scale::logarithmic, {},
          "How strongly sound over the threshold is turned down. Optical and Variable Mu get there gradually." },
        { "attackTime", "Attack", 0, 100, 40, Unit::percent, Scale::linear, {},
          "How long it takes to turn down, from the fastest that the model can do to its slowest. A higher ratio is faster. The display says the time." },
        { "releaseTime", "Release", 0, 100, 40, Unit::percent, Scale::linear, {},
          "How long it takes to recover, from the fastest that the model can do to its slowest. The display says the time. With Optical and Auto Release it is only the first step; the rest comes back slowly after a long loud passage." },
        common::toggle ("autoRelease", "Auto Release", false, "Recovers quickly after single hits and slowly after a long loud passage. Optical always does."),
        { "color", "Color", 0, 100, 50, Unit::percent, Scale::linear, {},
          "The harmonics of the circuit, which grow with the reduction. At 0 % only the level changes." },
        { "sidechainLowCut", "Sidechain Low Cut", lowCutOff, 500, lowCutOff, Unit::hertz, Scale::logarithmic, {},
          "Stops sound below this frequency from triggering compression. Off at the minimum." },
        { "stereoLink", "Stereo Link", 0, 100, 100, Unit::percent, Scale::linear, {},
          "At 100% both sides are turned down together, which keeps the stereo image still." },
        { "makeup", "Makeup", -12, 36, 0, Unit::decibels, Scale::linear, {}, "Raises the compressed sound to make up for lost level." },
        common::toggle ("autoMakeup", "Auto Makeup", true, "Adds what a sound at -10 dB would lose, so that more compression doesn't sound quieter."),
        common::mix,
        common::output,
        common::bypass
    };

    static_assert (std::size (table) == count);
};
}
