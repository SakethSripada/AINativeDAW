#pragma once

#include "dsp/Processor.h"
#include <array>

namespace daw::dsp::filter
{
/** The parameters are stored as positions in these lists, so only ever add to the end. */
enum class Model { stateVariable, ladder, comb, formant };
enum class Type { lowPass, bandPass, highPass, notch, peak, morph };
enum class LfoShape { sine, triangle, rampUp, rampDown, square, random };

enum class Parameter
{
    model, type, slope, cutoff, resonance, drive, morph, bass, damping, polarity,
    keyTrack, envelopeAmount, envelopeAttack, envelopeRelease, envelopeSource,
    lfoAmount, lfoShape, lfoSync, lfoRate, lfoDivision,
    mix, out, bypass, count
};

inline constexpr int numParameters = (int) Parameter::count;
inline constexpr int numTypes = 6;

/** In beats, matching the choices of lfoDivision. */
inline constexpr double divisions[] { 16, 8, 4, 2, 1, 0.5, 0.25, 0.125, 3, 1.5, 0.75, 0.375, 4.0 / 3, 2.0 / 3, 1.0 / 3, 1.0 / 6 };

std::span<const ParameterInfo> parameterTable();

/** Current values, in real units. */
class Values
{
public:
    float operator[] (Parameter p) const                { return values[(std::size_t) p]; }
    float& operator[] (Parameter p)                     { return values[(std::size_t) p]; }
    bool isOn (Parameter p) const                       { return (*this)[p] > 0.5f; }

    template <typename Choice>
    Choice choice (Parameter p) const                   { return (Choice) (int) ((*this)[p] + 0.5f); }

private:
    std::array<float, numParameters> values {};
};
}
