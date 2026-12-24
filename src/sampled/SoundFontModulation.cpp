#include "SoundFontModulation.h"
#include <algorithm>
#include <cmath>

namespace daw::sampled
{
namespace
{
constexpr int attenuationTarget = 48, levelByVelocity = 0x502, breath = 2;

double concave (double x)
{
    return x >= 1 ? 1.0 : std::min (1.0, -40.0 / 96 * std::log10 (1 - x));
}

/** The lowest seven bits of a source say what it is, the others how it is bent. */
double valueOf (int source, int key, int velocity)
{
    const int index = source & 0x7f;
    const bool isController = (source & 0x80) != 0, isDownwards = (source & 0x100) != 0, isBothWays = (source & 0x200) != 0;
    double x = 0;

    if (isController)     x = index == 7 ? 100 / 127.0 : index == 10 ? 0.5 : index == 11 ? 1.0 : 0.0;
    else if (index == 0)  return 1;
    else if (index == 2)  x = velocity / 127.0;
    else if (index == 3)  x = key / 127.0;
    else if (index == 14) x = 0.5;                      // pitch wheel

    if (isDownwards) x = 1 - x;
    const auto bend = [&] (double value)
    {
        switch (source >> 10)
        {
            case 0:  return value;
            case 1:  return concave (value);
            case 2:  return 1 - concave (1 - value);
            default: return value >= 0.5 ? 1.0 : 0.0;
        }
    };

    if (! isBothWays) return bend (x);
    const double side = 2 * x - 1;
    return side < 0 ? -bend (-side) : bend (side);
}
}

double FontModulator::at (int key, int velocity) const
{
    return amount * valueOf (source, key, velocity) * valueOf (scale, key, velocity);
}

bool FontModulator::replaces (const FontModulator& other) const
{
    return source == other.source && target == other.target && scale == other.scale;
}

bool FontModulator::isLevelByVelocity() const   { return source == levelByVelocity && target == attenuationTarget && scale == 0; }
bool FontModulator::isBentByVelocity() const    { return (source & 0xff) == 2 && (source >> 10) != 0 && amount != 0 && ! isLevelByVelocity(); }
bool FontModulator::needsBreath() const         { return (source & 0xff) == (0x80 | breath) && (source & 0x100) != 0 && target == attenuationTarget && amount > 300; }

void replaceOrAdd (FontModulators& list, const FontModulator& added)
{
    const auto same = std::find_if (list.begin(), list.end(), [&] (auto& m) { return added.replaces (m); });
    if (same != list.end()) *same = added;
    else list.push_back (added);
}
}
