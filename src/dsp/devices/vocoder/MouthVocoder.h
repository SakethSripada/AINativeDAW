#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/resample/Halfband.h"
#include "dsp/spectral/LinearPrediction.h"

namespace daw::dsp
{
/** Gives the played sound the mouth of the voice, as a talk box does. It works on what lies below 11 kHz, at a
    reduced sample rate and with a fixed delay. */
class MouthVocoder
{
public:
    struct Settings
    {
        double attackSeconds = 0.003, releaseSeconds = 0.035, shiftSemitones = 0;
        bool isFrozen = false;
    };

    /** Allocates. */
    void prepare (double sampleRate);
    void reset();

    /** From a voice, and from a played sound, to the output. */
    int latency() const                                 { return totalDelay; }

    /** Replaces the played sound, which comes out as late as the voice does. */
    void process (const float* voice, float* left, float* right, const Settings&, int numSamples);

private:
    /** Everything goes in pieces of this size, so that halving the rate always comes out even. */
    static constexpr int piece = 16;
    static constexpr int mostHalvings = 3;

    void processPiece (const Settings&);
    void processFrame (float voice, float& left, float& right, const Settings&);
    void readShape (double shiftSemitones);

    double rate = 24000;                                // of the reduced sound
    int halvings = 1, totalDelay = 0;
    std::array<HalfbandFir, mostHalvings> halvesVoice, halvesSound;

    std::array<std::array<float, piece>, 3> incoming {}, outgoing {};
    int filled = 0;

    std::vector<float> history, window, frame, lateLeft, lateRight;
    std::size_t written = 0, latest = 0;
    int hop = 96, untilHop = 0;
    MouthShape from, to, now;
    MouthFilter mouth;
    LinearSmoother thaw;                                // 0 while frozen
    double voicePower = 0, soundPower = 0, spokenPower = 0;
};
}
