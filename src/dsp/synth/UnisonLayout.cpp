#include "dsp/synth/UnisonLayout.h"
#include "dsp/core/Math.h"

namespace daw::dsp
{
namespace
{
/** Place of a copy between -1 and 1. Copies come center first, then in pairs moving outward. */
double placeOf (int copy, int count)
{
    if (count == 1)
        return 0;

    const bool isOdd = count % 2 == 1;

    if (isOdd && copy == 0)
        return 0;

    const int pair = isOdd ? (copy + 1) / 2 : copy / 2;
    const bool isUpper = isOdd ? copy % 2 == 1 : copy % 2 == 0;
    const double distance = (isOdd ? 2.0 * pair : 2.0 * pair + 1.0) / (count - 1);
    return isUpper ? distance : -distance;
}
}

void UnisonLayout::arrange (int count, const UnisonSpread& spread)
{
    const int numCenter = count % 2 == 1 ? 1 : count == 2 ? 0 : 2;
    const float centerGain = std::min (1.0f, (1.0f - spread.blend) * 4.0f);
    const float sideGain = count == 2 ? 1.0f : std::min (1.0f, spread.blend / 0.75f);
    float power = 0;

    for (int i = 0; i < count; ++i)
    {
        const auto n = (std::size_t) i;
        const double at = placeOf (i, count);
        const float gain = count == 1 || i < numCenter ? (count == 1 ? 1.0f : centerGain) : sideGain;
        power += gain * gain;

        const double cents = std::copysign (std::pow (std::abs (at), (double) spread.detuneCurve), at) * (double) spread.detuneCents;
        ratio[n] = (float) std::exp2 (cents / 1200.0);
        place[n] = (float) at;

        // Every other pair is swapped, so that neither side holds all the sharp copies.
        const bool isSwapped = (count % 2 == 1 ? (i + 1) / 2 : i / 2) % 2 == 1;
        const double pan = (isSwapped ? -at : at) * (double) spread.stereo;
        left[n] = gain * (float) (std::cos ((pan + 1.0) * pi / 4.0) * std::numbers::sqrt2);
        right[n] = gain * (float) (std::sin ((pan + 1.0) * pi / 4.0) * std::numbers::sqrt2);
    }

    const float scale = 1.0f / std::sqrt (power);

    for (std::size_t n = 0; n < (std::size_t) count; ++n)
    {
        left[n] *= scale;
        right[n] *= scale;
    }
}
}
