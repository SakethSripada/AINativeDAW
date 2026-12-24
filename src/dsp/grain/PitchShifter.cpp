#include "PitchShifter.h"
#include "dsp/grain/Grains.h"
#include <cmath>

namespace daw::dsp
{
namespace
{
constexpr double lowestNoteHz = 50;                     // whose waves can still be lined up
constexpr int coarseStep = 4, coarseCount = 128;
constexpr double easing = 1.0 / 32;                     // how gently a reader slows down behind the present
constexpr int fineStride = 3, fineCount = 192;
constexpr float clearlyBetter = 1.0e-4f;                // or silence and noise would add delay
}

void PitchShifter::prepare (double sampleRate, double grainSeconds)
{
    const double length = grainSeconds * sampleRate;
    fadeLength = std::max (16, (int) (length / 3));
    stepLength = std::max (fadeLength + 1, (int) (length * 2 / 3));
    longestLag = (int) (sampleRate / lowestNoteHz);
    glide = onePoleCoefficient (0.005, sampleRate);

    const double fastest = std::exp2 (mostSemitones / 12.0);
    const int compared = std::max (coarseStep * coarseCount, fineStride * fineCount);
    recording.prepare ((int) (fastest * (stepLength + fadeLength)) + 2 * longestLag + compared, 1);

    for (auto& channel : past)
        channel.assign ((std::size_t) (longestLag / coarseStep + coarseCount), 0.0f);

    reset();
}

void PitchShifter::reset()
{
    recording.reset();
    speed = wantedSpeed;
    cutoff = recording.speedFor (speed);
    age = stepLength;                                   // begin with a fresh grain
    position = fadingPosition = 0;
    likeness = 1;
}

void PitchShifter::setSemitones (float semitones)
{
    wantedSpeed = std::exp2 (std::clamp (semitones, -mostSemitones, mostSemitones) / 12.0);
}

StereoFrame PitchShifter::process (float left, float right)
{
    recording.write (left, right);

    if (speed != wantedSpeed)
    {
        speed += (wantedSpeed - speed) * glide;

        if (std::abs (speed - wantedSpeed) < 1.0e-9)
            speed = wantedSpeed;

        cutoff = recording.speedFor (speed);
    }

    if (age >= stepLength)
        beginNextGrain();

    auto frame = recording.readFinely (position, cutoff);

    if (age < fadeLength)
    {
        const auto old = recording.readFinely (fadingPosition, cutoff);
        const float in = GrainWindow::ramp (((float) age + 0.5f) / (float) fadeLength), out = 1.0f - in;

        // Waves that agree add up to a steady level by themselves. Others need more in the middle.
        const float level = 1.0f / std::sqrt (in * in + out * out + 2.0f * likeness * in * out);
        frame.left = level * (in * frame.left + out * old.left);
        frame.right = level * (in * frame.right + out * old.right);
        fadingPosition = nextPosition (fadingPosition);
    }

    position = nextPosition (position);
    ++age;
    return frame;
}

/** A shift that rises in the middle of a grain can bring it up to the present, where it must
    not go any faster than time. */
double PitchShifter::nextPosition (double from) const
{
    const double room = (double) (recording.written() - 1 - LiveRecording::reach) - from;
    return from + std::min (speed, 1.0 + easing * room);
}

void PitchShifter::beginNextGrain()
{
    const int length = stepLength + fadeLength;
    const double newest = recording.limitStart (1.0e15, speed, 1, length, 1) - std::max (0.0, speed - 1.0) / easing - coarseStep;
    const bool isFirst = recording.written() == 1;          // when there is nothing to compare yet

    if (isFirst)
        position = newest;

    const auto match = isFirst ? Match { newest, 1.0f } : findMatch (newest, position);
    fadingPosition = position;
    position = match.position;
    likeness = match.likeness;
    age = 0;
}

/** Looks back from the newest place a grain should start, and coarseStep past it, for the one
    whose recent past is most like that of the reference. */
PitchShifter::Match PitchShifter::findMatch (double newest, double reference)
{
    const auto whole = (std::int64_t) std::floor (reference);
    const auto first = (std::int64_t) std::floor (newest);
    const int centre = findRoughLag (first, whole);
    int bestLag = centre;
    float best = -1;

    for (int lag = centre - coarseStep + 1; lag < centre + coarseStep; ++lag)
        if (const float likenessThere = compare (first - lag, whole); likenessThere > best + clearlyBetter)
        {
            best = likenessThere;
            bestLag = lag;
        }

    // The top of a parabola through the best and its neighbours is closer than a whole sample.
    double offset = 0;

    if (best < 0.99999f)
    {
        const float later = compare (first - bestLag + 1, whole), earlier = compare (first - bestLag - 1, whole);
        const float curvature = later + earlier - 2.0f * best;

        if (curvature < 0.0f)
            offset = std::clamp (0.5 * (double) (earlier - later) / curvature, -0.5, 0.5);
    }

    return { (double) (first - bestLag) + offset + (reference - (double) whole), std::max (0.0f, best) };
}

/** Compares every fourth sample at every fourth place. */
int PitchShifter::findRoughLag (std::int64_t first, std::int64_t reference)
{
    std::array<std::array<float, coarseCount>, 2> wanted;

    for (int i = 0; i < coarseCount; ++i)
    {
        const auto frame = at (reference - i * coarseStep);
        wanted[0][(std::size_t) i] = frame.left;
        wanted[1][(std::size_t) i] = frame.right;
    }

    for (std::size_t i = 0; i < past[0].size(); ++i)
    {
        const auto frame = at (first - (std::int64_t) i * coarseStep);
        past[0][i] = frame.left;
        past[1][i] = frame.right;
    }

    int bestLag = 0;
    float best = -1;

    for (std::size_t lag = 0; lag + coarseCount <= past[0].size(); ++lag)
    {
        std::array<float, 4> products {}, powers {};

        for (std::size_t c = 0; c < 2; ++c)
            for (std::size_t i = 0; i < coarseCount; i += 4)
                for (std::size_t j = 0; j < 4; ++j)
                {
                    const float x = past[c][lag + i + j];
                    products[j] += x * wanted[c][i + j];
                    powers[j] += x * x;
                }

        const float product = products[0] + products[1] + products[2] + products[3];
        const float power = powers[0] + powers[1] + powers[2] + powers[3] + 1.0e-12f;

        // The reference's own power is the same for all of them.
        if (const float likenessThere = product / std::sqrt (power); likenessThere > best + clearlyBetter)
        {
            best = likenessThere;
            bestLag = (int) lag * coarseStep;
        }
    }

    return bestLag;
}

/** The correlation between the stretches of audio before two frames, from -1 to 1. */
float PitchShifter::compare (std::int64_t a, std::int64_t b) const
{
    float product = 0, powerA = 1.0e-12f, powerB = 1.0e-12f;

    for (int i = 0; i < fineCount; ++i)
    {
        const auto x = at (a - i * fineStride), y = at (b - i * fineStride);
        product += x.left * y.left + x.right * y.right;
        powerA += x.left * x.left + x.right * x.right;
        powerB += y.left * y.left + y.right * y.right;
    }

    return product / std::sqrt (powerA * powerB);
}
}
