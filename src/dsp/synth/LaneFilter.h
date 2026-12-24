#pragma once

#include "dsp/synth/FilterKernel.h"
#include "dsp/filter/Comb.h"
#include <array>
#include <memory>
#include <string_view>

namespace daw::dsp::polysynth
{
/** Projects save positions in this list: add new types at the end. */
enum class FilterType
{
    lowPass12, lowPass24, bandPass12, bandPass24, highPass12, highPass24, notch, peak, morph,
    ladder24, ladder12, ladderBand, ladderHigh, combPlus, combMinus, formant,
    diodeLow, diodeBand, analogLow12, analogLow24, analogBand, analogHigh
};

inline constexpr std::string_view filterTypeNames[] {
    "Low pass 12", "Low pass 24", "Band pass 12", "Band pass 24", "High pass 12", "High pass 24", "Notch", "Peak", "Morph",
    "Ladder 24", "Ladder 12", "Ladder band", "Ladder high", "Comb +", "Comb -", "Formant",
    "Diode low pass", "Diode band pass", "Analog low pass 12", "Analog low pass 24", "Analog band pass", "Analog high pass" };

struct FilterSettings
{
    float cutoffHz = 20000, driveDb = 0;
    float resonance = 0, morph = 0, mix = 1;            // 0 to 1

    bool operator== (const FilterSettings&) const = default;
};

FilterFamily familyOf (FilterType);

/** The numbers the kernel ramps between. */
FilterValues designFilter (FilterType, const FilterSettings&, double sampleRate);

/** One filter of one voice: its state, and the ramp toward its current settings. Voices take
    a lane each and are filtered in batches, unlike dsp::VoiceFilter, which works alone. */
class LaneFilter
{
public:
    void start (FilterType, std::span<float> leftMemory, std::span<float> rightMemory);

    /** Heads for new settings over the given number of samples. The first call after start()
        jumps. Say whether the previous ramp was played to its end. */
    void setTarget (const FilterSettings&, double sampleRate, int samples, bool hasArrived);

    /** Processes the comb types, which have no use for lanes. */
    void processComb (float* left, float* right, int numSamples);

    FilterFamily family() const         { return familyOf (type); }
    FilterLane& lane()                  { return state; }

private:
    FilterType type = FilterType::lowPass24;
    FilterSettings settings;
    FilterValues target {};
    float longestDelay = 0;
    bool hasStarted = false;
    FilterLane state;
    std::array<Comb, 2> combs;
};
}
