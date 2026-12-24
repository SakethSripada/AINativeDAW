#include "PsolaVoice.h"
#include "dsp/grain/Grains.h"
#include <utility>

namespace daw::dsp
{
namespace
{
/** Grains are begun a little early, so that rounding never cuts into them. */
constexpr double early = 3.0;

/** The most by which a pitch can move, either way. */
constexpr double mostSemitones = 36;
}

int PsolaVoice::latency (const VoicePitchTracker& tracker)
{
    // Half a grain is played before its centre, and by then the mark at its centre has to be known.
    return (int) std::ceil (tracker.longestDelay() + 0.5 * tracker.longestPeriod() + early + 1.0);
}

void PsolaVoice::reset()
{
    numGrains = 0;
    isSinging = isFirst = false;
    run = 0;
    lastMark = -1;
    fade = {};
}

double PsolaVoice::ratioAt (const PitchHistory& history, const Motion& motion, double time) const
{
    const double semitones = motion.share * history.at (time).shift + motion.semitones;
    return semitones == 0.0 ? 1.0 : std::exp2 (std::clamp (semitones, -mostSemitones, mostSemitones) / 12.0);
}

float PsolaVoice::restAt (double time) const
{
    const auto x = (float) std::clamp ((time - fade.start) / fade.length, 0.0, 1.0);
    return fade.from + (fade.to - fade.from) * GrainWindow::ramp (x);
}

void PsolaVoice::fadeRest (float target, double from, double length)
{
    fade = { restAt (from), target, from, std::max (1.0, length) };
}

/** Finds the next note, if it is time to begin with it. */
bool PsolaVoice::begin (const PitchMarks& marks, const PitchHistory& history, double now)
{
    for (auto i = std::max (marks.begin(), lastMark + 1); i < marks.end(); ++i)
    {
        const auto& mark = marks[i];
        const double period = std::exp2 (history.at (mark.time).octaves);

        // A note that is known too late begins with one of its next marks.
        if (mark.run <= run || mark.time < now + 0.4 * period) continue;
        if (mark.time - period - early > now) return false;

        run = mark.run;
        isSinging = isFirst = true;
        lastMark = i;
        centre = mark.time;
        start = now;
        return true;
    }

    return false;
}

std::int64_t PsolaVoice::nearestMark (const PitchMarks& marks) const
{
    auto nearest = lastMark;

    for (auto i = std::max (marks.begin(), lastMark - 4); i < marks.end(); ++i)
        if (marks[i].run == run && std::abs (marks[i].time - centre) < std::abs (marks[nearest].time - centre))
            nearest = i;

    return nearest;
}

void PsolaVoice::launch (const LiveRecording& input, const PitchMarks& marks, const PitchHistory& history, const Motion& motion,
                         std::int64_t mark, double before, double now)
{
    const double source = marks[mark].time, period = std::exp2 (history.at (source).octaves);
    const double midway = centre + 0.5 * period, ratio = ratioAt (history, motion, midway);
    const double speed = motion.formantSemitones == 0.0 ? 1.0 : std::exp2 (motion.formantSemitones / 12.0);
    const double shorter = std::max (1.0, speed);
    before = std::clamp (before / shorter, 1.0, std::max (1.0, centre - now));

    // With more grains in each second the voice would get louder, and with shorter ones softer.
    const auto gain = (float) std::sqrt (shorter / ratio);

    if (numGrains < grains.size())
        grains[numGrains++] = { centre, source, before, period / shorter, speed, gain, mark, input.speedFor (speed) };

    if (std::exchange (isFirst, false)) fadeRest (0.0f, centre - before, before);
    lastMark = mark;
    lastCentre = centre;
    centre += std::exp2 (history.at (midway).octaves) / ratio;
    start = centre - period / shorter - early;
}

void PsolaVoice::launchDue (const LiveRecording& input, const PitchMarks& marks, const PitchHistory& history, const Motion& motion, double now)
{
    // The number of rounds has a limit only to be safe.
    for (int round = 0; round < 64; ++round)
    {
        if ((! isSinging && ! begin (marks, history, now)) || start > now) return;

        const double period = std::exp2 (history.at (centre).octaves);
        if (isFirst) { launch (input, marks, history, motion, lastMark, period, now); continue; }

        // Without a shift, grains return to the places they came from.
        if (const auto next = lastMark + 1; next < marks.end() && marks[next].run == run && motion.formantSemitones == 0.0 && ratioAt (history, motion, centre) == 1.0)
        {
            const double before = marks[next].time - marks[lastMark].time;
            centre = lastCentre + before;
            launch (input, marks, history, motion, next, before, now);
            continue;
        }

        const auto nearest = nearestMark (marks);
        const double distance = centre - marks[nearest].time;

        if (distance > 3.0 * period || (marks.isOver (run) && distance > 0.6 * period))
        {
            isSinging = false;
            fadeRest (1.0f, std::max (now, lastCentre), period);
            continue;
        }

        launch (input, marks, history, motion, nearest, period, now);
    }
}

void PsolaVoice::renderGrain (Grain& g, const LiveRecording& input, double time, int numSamples, float* left, float* right) const
{
    const int first = std::max (0, (int) std::ceil (g.centre - g.before - time));
    const int last = std::min (numSamples, (int) std::ceil (g.centre + g.after - time));
    const double rise = 1.0 / g.before, fall = 1.0 / g.after;

    for (int n = first; n < last; ++n)
    {
        const double t = time + n - g.centre;
        const float level = g.gain * GrainWindow::ramp ((float) (t < 0 ? 1.0 + t * rise : 1.0 - t * fall));
        const auto frame = input.readFinely (g.source + t * g.speed, g.cutoff);
        left[n] += level * frame.left;
        right[n] += level * frame.right;
    }
}

void PsolaVoice::render (const LiveRecording& input, const PitchMarks& marks, const PitchHistory& history, const Motion& motion,
                         double time, int numSamples, float* left, float* right, float* rest)
{
    if (history.isEmpty())
    {
        std::fill_n (rest, numSamples, 1.0f);
        return;
    }

    // Short steps, so that the size of a chunk doesn't decide when a grain begins.
    for (int n = 0; n < numSamples; ++n)
    {
        launchDue (input, marks, history, motion, time + n);
        rest[n] = restAt (time + n);
    }

    for (std::size_t i = 0; i < numGrains;)
    {
        auto& g = grains[i];

        if (! g.isWhole && time + numSamples > g.centre)
        {
            if (g.speed == 1.0 && g.mark + 1 < marks.end() && ! marks[g.mark + 1].isFirst)
                g.after = marks[g.mark + 1].time - marks[g.mark].time;

            g.isWhole = true;
        }

        renderGrain (g, input, time, numSamples, left, right);

        if (g.centre + g.after <= time + numSamples) g = grains[--numGrains];
        else                                         ++i;
    }
}
}
