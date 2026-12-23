#pragma once

#include "notation/Time.h"
#include <vector>

/** Automation as text: "1=200Hz 5=8kHz~.5 9=On_". Each point is a position in the song and a
    value; ~ bends the way to the next point and _ holds the value until then. */
namespace daw::notation
{
struct CurvePoint
{
    Position at;
    std::string value;          // as written, because only the parameter knows what it means
    float bend = 0;             // -1 to 1: above 0 starts slowly, below 0 starts fast. 1 holds the value

    bool operator== (const CurvePoint&) const = default;
};

inline constexpr float hold = 1.0f;

/** The points in time order. */
Result<std::vector<CurvePoint>> parseCurve (std::string_view);
std::string printCurve (const std::vector<CurvePoint>&);
}
