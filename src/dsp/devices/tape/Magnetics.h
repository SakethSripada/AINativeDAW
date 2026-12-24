#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/devices/tape/TapeParameters.h"
#include "dsp/filter/DcBlocker.h"
#include "dsp/filter/Shelf.h"
#include "dsp/filter/StereoSection.h"
#include "dsp/nonlinear/SoftSaturator.h"
#include "dsp/resample/Oversampler.h"

namespace daw::dsp::tape
{
/** Recording on a medium and playing it back.

    Highs are lifted before they are recorded and lowered after, more so on slow tape, so they saturate
    first. A particle only turns over when the field has moved far enough, which a well set bias hides:
    without enough of it quiet sound sticks. That is what the play operators do, each of which follows
    its input only once it is pushed. Playing back loses highs and lifts the lows. */
class Magnetics
{
public:
    static constexpr int maxChunk = 64;

    /** Allocates. */
    void prepare (double sampleRate);
    void reset (const Values&);
    void set (const Values&);
    void process (float* left, float* right, int numSamples);
    int latencySamples() const                          { return oversampler.latencySamples(); }

    /** The gain at a frequency for quiet sound with the bias well set, for drawing. */
    static double responseDb (const Values&, double hz);

private:
    /** What the settings ask for, in numbers that can glide. */
    struct Goal
    {
        double emphasisDb, emphasisHz, lossHz, bumpHz, bumpDb, sheenDb, uneven, stick;
    };

    static Goal goalFor (const Values&);
    static constexpr int numNumbers = 8, tick = 16, numPlays = 3;

    void updateFilters();

    double sampleRate = 48000, glide = 1;
    std::array<double, numNumbers> now {}, wanted {};
    bool isMoving = false;
    int untilTick = 0;
    LinearSmoother gain, makeup;
    Oversampler oversampler;
    std::array<Double2, numPlays> plays {};
    SoftSaturator saturator;
    std::array<Shelf, 2> before, after, sheen;
    Shelf::Settings emphasis, deemphasis, sheenShape;
    std::array<StereoSection, 2> loss;
    std::array<StereoSection::Coefficients, 2> lossShapes;
    StereoSection bump;
    StereoSection::Coefficients bumpShape;
    std::array<DcBlocker<double>, 2> blockers;
    std::array<float, maxChunk> gains, makeups;
};
}
