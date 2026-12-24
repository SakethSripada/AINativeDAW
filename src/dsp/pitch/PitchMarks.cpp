#include "PitchMarks.h"
#include "dsp/core/Math.h"
#include <complex>

namespace daw::dsp
{
namespace
{
/** How far the energy of the period around a moment lies from it, in periods from -0.5 to 0.5, and how
    clearly it is gathered in one place, from 0 to 1. */
struct Centre { double offset, clarity; };

Centre centreOfEnergy (const VoicePitchTracker::Measured& audio, double time, double period)
{
    const double middle = audio.frameAt (time), length = period / audio.samplesPerFrame;
    const auto first = (std::int64_t) std::ceil (middle - 0.5 * length), last = (std::int64_t) std::floor (middle + 0.5 * length);
    const auto step = std::polar (1.0, twoPi / length);
    auto turn = std::polar (1.0, twoPi * ((double) first - middle) / length);
    std::complex<double> sum = 0;
    double all = 1.0e-20;

    for (auto n = first; n <= last; ++n, turn *= step)
    {
        const double x = audio.at (n), energy = x * x;
        sum += energy * turn;
        all += energy;
    }

    return { std::arg (sum) / twoPi, std::abs (sum) / all };
}
}

void PitchMarks::reset()
{
    count = currentRun = 0;
    isSinging = false;
}

void PitchMarks::add (double time, bool isFirst)
{
    marks[(std::size_t) count++ % marks.size()] = { time, currentRun, isFirst };
}

void PitchMarks::update (const VoicePitchTracker& tracker, const PitchHistory& history)
{
    const auto& newest = tracker.reading();
    const auto audio = tracker.measured();

    if (! newest.isVoiced)
    {
        isSinging = false;
        return;
    }

    if (! isSinging)
    {
        isSinging = true;
        ++currentRun;
        add (newest.time + newest.period * centreOfEnergy (audio, newest.time, newest.period).offset, true);
    }

    // The audio half a period after the newest reading is there, and the pitch can't move far until then.
    for (int most = 0; most < 32; ++most)
    {
        // The period that counts is that of the way between the marks, not at its start.
        const double last = (*this)[count - 1].time, before = std::exp2 (history.at (last).octaves);
        const double period = std::exp2 (history.at (last + 0.5 * before).octaves), expected = last + period;
        if (expected > newest.time + 0.5 * newest.period) return;

        // Moving only part of the way keeps the marks steady when the vowel changes or there is noise.
        const auto centre = centreOfEnergy (audio, expected, period);
        add (expected + 0.04 * period * centre.offset * std::min (1.0, 3.0 * centre.clarity), false);
    }
}
}
