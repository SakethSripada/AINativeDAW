#pragma once

#include "dsp/control/RandomLfo.h"
#include "dsp/control/Smoother.h"
#include "dsp/core/Random.h"
#include "dsp/delay/SincDelayLine.h"
#include "dsp/devices/tape/TapeParameters.h"

namespace daw::dsp::tape
{
/** The motor: wavering pitch, and moments in which the medium loses contact.

    Standing still it is a delay of a whole number of samples, which it reports. */
class Transport
{
public:
    static constexpr double turnHz = 100.0 / 3 / 60;    // of a record

    /** Allocates. */
    void prepare (double sampleRate);
    void reset (const Values&);
    void set (const Values&);
    void process (float* left, float* right, int numSamples);

    int latencySamples() const                          { return middle; }

    /** For drawing: how far the pitch is off just now, in cents, and how much of the level is left. */
    float cents() const                                 { return shownCents; }
    float contact() const                               { return shownContact; }

    /** Counts of samples between values for drawing. */
    static constexpr int tick = 16;

private:
    /** One place where the medium is damaged, passing by the head. */
    struct Dropout
    {
        int length = 0, position = 0;                   // in ticks
        float depth = 0;
        float next();
    };

    void beginTick();

    double sampleRate = 48000;
    int middle = 0, untilTick = 0;
    float wowAmount = 0, flutterAmount = 0, dropoutAmount = 0;
    Medium kind = Medium::reel;
    LinearSmoother wowDepth, flutterDepth;              // in samples of delay
    LinearSmoother wowHz, wowSteady, flutterHz;
    double wowPhase = 0;
    std::array<double, 2> flutterPhases {};
    std::array<RandomLfo, 3> wander;
    Random random { 21 };
    std::array<Dropout, 2> dropouts;

    std::array<SincDelayLine, 2> lines;
    double delay = 0, delayStep = 0, delayGoal = 0;
    std::array<float, 2> level { 1, 1 }, levelStep {}, low {};
    double dull = 1;                                    // coefficient of the filter for lost highs
    float shownCents = 0, shownContact = 1;
};
}
