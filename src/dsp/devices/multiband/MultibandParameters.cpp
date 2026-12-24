#include "MultibandParameters.h"
#include "dsp/devices/CommonParameters.h"
#include "dsp/devices/LabelText.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace daw::dsp::multiband
{
namespace
{
constexpr std::string_view bandCounts[] { "1", "2", "3", "4", "5", "6" };
constexpr std::string_view kinds[] { "Filters", "Linear phase", "Dynamic EQ" };
constexpr std::string_view lowModes[] { "Lift", "Lower" };
constexpr float lowestSplit = 20, highestSplit = 20000;
constexpr float closest = 1.26f;                        // a third of an octave

constexpr ParameterInfo split (std::string_view id, std::string_view name, float hz)
{
    return { id, name, lowestSplit, highestSplit, hz, Unit::hertz, Scale::logarithmic, {}, "Where one band ends and the next begins. The splits stay in order and a third of an octave apart; one that is too low is moved up." };
}

constexpr std::array<ParameterInfo, numGlobals> globals
{
    common::choice ("bands", "Bands", bandCounts, 2, "How many parts the sound is cut into. Three suit most things.", false),
    split ("split1", "Split 1", 120), split ("split2", "Split 2", 2500), split ("split3", "Split 3", 6000),
    split ("split4", "Split 4", 10000), split ("split5", "Split 5", 15000),
    ParameterInfo { "input", "Input", -24, 24, 0, Unit::decibels, Scale::linear, {}, "Level before the bands. Higher drives all of them harder." },
    ParameterInfo { "amount", "Amount", 0, 100, 100, Unit::percent, Scale::linear, {}, "How much of the change in level is applied, without blending in a second copy of the sound." },
    ParameterInfo { "downward", "Downward", 0, 200, 100, Unit::percent, Scale::linear, {}, "Scales everything that turns sound down." },
    ParameterInfo { "upward", "Upward", 0, 200, 100, Unit::percent, Scale::linear, {}, "Scales everything that turns sound up, which brings out detail and tails." },
    ParameterInfo { "time", "Time", 10, 1000, 100, Unit::percent, Scale::logarithmic, {}, "Stretches the attack and release of all bands. Low is tight and aggressive, high is smooth." },
    ParameterInfo { "stereoLink", "Stereo Link", 0, 100, 100, Unit::percent, Scale::linear, {}, "At 100% both sides change together, which keeps the stereo image still." },
    common::mix,
    common::output,
    common::bypass,
    common::choice ("kind", "Bands Are", kinds, 0, "Filters cut without delay, but turn the phase around the splits. Linear phase leaves it alone and delays by 53 to 58 ms; "
                                                     "before hard hits lows can begin early. Dynamic EQ doesn't cut the sound at all: gentle shelves move with the bands, and at rest it passes untouched.", false)
};

/** Names are written without the band's prefix, which is added below. */
constexpr std::array<ParameterInfo, numPerBand> perBand
{
    ParameterInfo { "threshold", "Threshold", -60, 0, -24, Unit::decibels, Scale::linear, {}, "The level above which the band is turned down." },
    ParameterInfo { "ratio", "Ratio", 1, infiniteRatio, 2, Unit::ratio, Scale::logarithmic, {}, "How strongly the band is turned down above the threshold. 1 leaves it alone, and the top setting is infinite." },
    ParameterInfo { "lowThreshold", "Low Threshold", -80, 0, -50, Unit::decibels, Scale::linear, {}, "The level below which quiet sound is lifted or lowered." },
    ParameterInfo { "lowRatio", "Low Ratio", 1, infiniteRatio, 1, Unit::ratio, Scale::logarithmic, {}, "How strongly quiet sound is lifted or lowered. 1 leaves it alone." },
    common::choice ("lowMode", "Quiet Sound", lowModes, 0, "Lift brings out quiet detail and leaves noise alone, Lower pushes it further down."),
    ParameterInfo { "attack", "Attack", 0.1f, 500, 10, Unit::milliseconds, Scale::logarithmic, {}, "How quickly the band reacts when it gets louder. Longer lets more of each hit through." },
    ParameterInfo { "release", "Release", 5, 3000, 120, Unit::milliseconds, Scale::logarithmic, {}, "How quickly the band reacts when it gets quieter." },
    ParameterInfo { "knee", "Knee", 0, 24, 6, Unit::decibels, Scale::linear, {}, "The width of the gradual transition around the thresholds." },
    ParameterInfo { "range", "Range", 0, 36, 36, Unit::decibels, Scale::linear, {}, "The most the band is turned down. It is lifted by this much too, but never by more than 24 dB." },
    ParameterInfo { "gain", "Gain", -24, 24, 0, Unit::decibels, Scale::linear, {}, "Level of the band afterward." },
    common::toggle ("sidechain", "Use Sidechain", true, "Reacts to the same band of the sidechain when a track is routed there. Off, the band listens to itself."),
    common::toggle ("solo", "Solo", false, "Plays only the bands with Solo on."),
    common::toggle ("mute", "Mute", false, "Silences the band.")
};

struct Label
{
    LabelText id, name;
};

constexpr auto labels = []
{
    std::array<Label, maxBands * numPerBand> all {};

    for (int band = 0; band < maxBands; ++band)
        for (int p = 0; p < numPerBand; ++p)
        {
            auto& label = all[(std::size_t) (band * numPerBand + p)];
            label.id.add ("b").add (band + 1).add (".").add (perBand[(std::size_t) p].id);
            label.name.add ("Band ").add (band + 1).add (" ").add (perBand[(std::size_t) p].name);
        }

    return all;
}();

constexpr auto table = []
{
    std::array<ParameterInfo, numParameters> all {};

    for (std::size_t i = 0; i < numGlobals; ++i)
        all[i] = globals[i];

    for (int band = 0; band < maxBands; ++band)
        for (int p = 0; p < numPerBand; ++p)
        {
            const auto& label = labels[(std::size_t) (band * numPerBand + p)];
            auto& info = all[indexOf (band, (PerBand) p)];
            info = perBand[(std::size_t) p];
            info.id = label.id.view();
            info.name = label.name.view();
        }

    return all;
}();

constexpr auto meterLabels = []
{
    std::array<Label, 2 * maxBands> all {};

    for (int band = 0; band < maxBands; ++band)
    {
        auto& level = all[(std::size_t) (2 * band)];
        auto& gain = all[(std::size_t) (2 * band + 1)];
        level.id.add ("b").add (band + 1).add (".level");
        level.name.add ("Band ").add (band + 1).add (" Level");
        gain.id.add ("b").add (band + 1).add (".gainChange");
        gain.name.add ("Band ").add (band + 1).add (" Gain Change");
    }

    return all;
}();

constexpr auto meterInfos = []
{
    std::array<MeterInfo, 2 + 2 * maxBands> all {};
    all[inputMeter] = { "inputLevel", "Input Level", Unit::decibels };
    all[outputMeter] = { "outputLevel", "Output Level", Unit::decibels };

    for (std::size_t i = 0; i < meterLabels.size(); ++i)
        all[i + 2] = { meterLabels[i].id.view(), meterLabels[i].name.view(), Unit::decibels };

    return all;
}();
}

std::span<const ParameterInfo> parameterTable()         { return table; }
std::span<const MeterInfo> meterTable()                 { return meterInfos; }

std::array<float, maxBands - 1> splitsFrom (std::span<const float> values, int numBands)
{
    std::array<float, maxBands - 1> splits {};
    float lowest = lowestSplit;

    // Each leaves room for those above it, and none passes the one below.
    for (int i = 0; i < maxBands - 1; ++i)
    {
        const int above = std::max (0, numBands - 2 - i);
        const float highest = highestSplit / std::pow (closest, (float) above);
        auto& hz = splits[(std::size_t) i];
        hz = std::clamp (values[indexOf (Global::split1) + (std::size_t) i], std::min (lowest, highest), highest);
        lowest = hz * closest;
    }

    return splits;
}
}
