#pragma once

#include <cstdint>
#include <vector>

namespace daw::dsp
{
/** Which frame of a recording is heard at which frame of the result, as straight lines between points. */
class TimeMap
{
public:
    struct Point { double output = 0, input = 0; };

    /** Both have to rise. Before the first and after the last point it goes on at the same speed. */
    explicit TimeMap (std::vector<Point>);

    double inputAt (double output) const;
    double outputAt (double input) const;

    /** Frames of input for each of output. */
    double speedAt (double output) const;

    const std::vector<Point>& points() const        { return list; }

    /** For a recording that was made this many times shorter. */
    TimeMap withInputDividedBy (double factor) const;

    /** The same for what lies between two attacks, both frames of the input, except that the recording plays at
        its own speed before the first and for a moment after it. What that takes or gives comes from the
        rest of the time up to the next one. */
    TimeMap between (double attack, double next, double kept) const;

private:
    std::vector<Point> list;
};
}
