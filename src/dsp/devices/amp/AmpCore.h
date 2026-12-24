#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/devices/amp/AmpParameters.h"
#include "dsp/devices/amp/ToneStack.h"
#include "dsp/nonlinear/SoftSaturator.h"
#include "dsp/resample/Oversampler.h"

namespace daw::dsp::amp
{
/** The amplifier without its speaker:

        tight -> one to four tubes -> tone controls -> power stage with its supply -> presence and depth

    A tone that peaks at -14 dBFS comes out about as loud as it went in, whatever the gain. */
class AmpCore
{
public:
    static constexpr int maxChunk = 64;

    /** Allocates. */
    void prepare (double sampleRate);
    void reset (const Values&);
    void set (const Values&);
    void process (float* left, float* right, int numSamples);
    int latencySamples() const                          { return oversampler.latencySamples(); }

    /** What the filters after the tubes do to a frequency, for drawing. */
    static double toneDb (const Values&, double hz);

private:
    static constexpr int maxStages = 4, tick = 16;

    /** A high-pass or low-pass of first order. */
    struct Pole
    {
        Double2 state;
        Double2 low (Double2 x, double c)               { const Double2 step = (x - state) * c, y = state + step; state = y + step; return y; }
        Double2 high (Double2 x, double c)              { return x - low (x, c); }
    };

    struct Stage
    {
        SoftSaturator curve;
        Pole coupling, capacitance;
        Double2 grid;                                   // how far loud notes have pushed the tube aside
    };

    void adoptModel();
    void updateFilters();
    void clear();
    void processTick (float* left, float* right, int numSamples);

    double sampleRate = 48000, highRate = 384000;
    int factor = 8, untilTick = 0;
    Values values {};
    Model active = Model::breakup;
    LinearSmoother stageGain, powerGain, makeup;        // in dB, so that they stay in step on the way
    LinearSmoother sagAmount, brightShare, fade;
    std::array<double, 6> knobs {}, wanted {};          // tight, bass, middle, treble, presence, depth
    double glide = 1;
    bool areKnobsMoving = false;

    Oversampler oversampler;
    std::array<Stage, maxStages> stages;
    ToneStack stack;
    Pole tightCut, brightCut, presenceSplit, depthLow, depthHigh;
    SoftSaturator power;
    Double2 supply;
    double tightC = 0, brightC = 0, couplingC = 0, capacitanceC = 0, presenceC = 0, depthLowC = 0, depthHighC = 0, gridUp = 0, gridDown = 0, supplyUp = 0, supplyDown = 0;
    double presenceGain = 0, depthGain = 0;
};
}
