#pragma once

#include "dsp/Processor.h"
#include <array>

namespace daw::dsp::multiband
{
inline constexpr int maxBands = 6;

/** Parameters that apply to the whole device, in table order. The bands follow. */
enum class Global { bands, split1, split2, split3, split4, split5, input, amount, downward, upward, time, stereoLink, mix, output, bypass, kind, count };

/** Every band's parameters, in table order. */
enum class PerBand { threshold, ratio, lowThreshold, lowRatio, lowMode, attack, release, knee, range, gain, sidechain, solo, mute, count };

/** What happens to sound below the low threshold. */
enum class LowMode { lift, lower };

/** How the sound is taken apart, or that it isn't. */
enum class Kind { filters, linear, equalizer };

inline constexpr int numGlobals = (int) Global::count;
inline constexpr int numPerBand = (int) PerBand::count;
inline constexpr int numParameters = numGlobals + maxBands * numPerBand;

/** The top of both ratios stands for infinity. */
inline constexpr float infiniteRatio = 100;

/** Ids are "bands", "split1" and so on, then "b1.threshold" up to "b6.mute". */
std::span<const ParameterInfo> parameterTable();

/** Input and output level, then for each band "b1.level" and "b1.gain", which is negative when it is turned down. */
std::span<const MeterInfo> meterTable();

constexpr std::size_t indexOf (Global p)                { return (std::size_t) p; }
constexpr std::size_t indexOf (int band, PerBand p)     { return (std::size_t) (numGlobals + band * numPerBand + (int) p); }

inline constexpr std::size_t inputMeter = 0, outputMeter = 1;
constexpr std::size_t levelMeterOf (int band)           { return (std::size_t) (2 + 2 * band); }
constexpr std::size_t gainMeterOf (int band)            { return (std::size_t) (3 + 2 * band); }

/** The splits in use for a number of bands, in order and at least a third of an octave apart, whatever is set. */
std::array<float, maxBands - 1> splitsFrom (std::span<const float> values, int numBands);
}
