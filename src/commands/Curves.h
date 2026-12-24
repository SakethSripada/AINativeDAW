#pragma once

#include "commands/Transaction.h"
#include <functional>
#include <vector>

/** Cutting curves into stretches and putting those together in another order, for automation and tempo alike. */
namespace daw::commands
{
using notation::Ticks;

struct Curve
{
    struct Point { Ticks at = 0; double value = 0; float bend = 0; bool isJoint = false; };

    std::vector<Point> points;
    std::function<double (Ticks)> valueAt;      // also between the points

    /** Such a curve is the same in every order. */
    bool isFlat() const;
};

/** Part of a curve and where it goes. A held one stays at the value that it has at its beginning. */
struct Stretch
{
    const Curve* curve = nullptr;
    Ticks from = 0, end = 0, to = 0;
    bool isHeld = false;
};

/** The end of the last stretch, which has none. */
inline constexpr Ticks restOfSong = std::numeric_limits<Ticks>::max() / 4;

/** The stretches as one curve. Where two meet it jumps from the value that the first had reached to the value
    that the next one starts with. */
std::vector<Curve::Point> join (const std::vector<Stretch>&);

Curve readCurve (const Project&, te::AutomatableParameter&);
void writeCurve (const Project&, te::AutomatableParameter&, const std::vector<Curve::Point>&);
}
