#pragma once

#include "base/Result.h"
#include <vector>

namespace daw::modulation
{
/** How far along the way from one value to the next a bent line is, from 0 to 1. The bend is as
    in notation::CurvePoint, and the shape the one the engine gives automation. */
double bentShape (double x, double bend);

/** One cycle made of straight lines, which knows its average over any stretch of time.
    Averaging is how jumps are smoothed without keeping a state. */
class CycleShape
{
public:
    struct Point { double x = 0, y = 0; };          // x from 0 to 1

    /** Points with the same x make a jump. The line goes on from the last point to the first
        of the next cycle. */
    explicit CycleShape (std::vector<Point>);

    double value (double x) const;

    /** From the start of the first cycle to any place, in cycles. */
    double integral (double cycles) const;

private:
    std::vector<Point> points;
    std::vector<double> areas;                      // up to each point

    std::size_t lineAt (double x) const;
};

/** Reads "0=0 0.25=1~.5 0.5=0.3_ 0.75=0": places in the cycle from 0 to 1 and values from -1 to 1.
    ~ and _ mean the same as in automation. */
Result<CycleShape> parseCycle (std::string_view);

/** Reads "100 0 50 -20" as values from -1 to 1. */
Result<std::vector<float>> parseSteps (std::string_view);
}
