#pragma once

#include "dsp/control/Smoother.h"
#include "dsp/filter/BandBank.h"
#include <atomic>

namespace daw::dsp
{
/** The classic vocoder: the level of the voice in each band sets the level of the played sound there. */
class BandVocoder
{
public:
    /** Gains are worked out once in so many samples and glide in between. */
    static constexpr int tick = 16;

    struct Settings
    {
        int bands = 24;
        double lowHz = 90, highHz = 9000, shiftSemitones = 0;
        double attackSeconds = 0.003, releaseSeconds = 0.035;
        float whiten = 0.7f;                            // 0 to 1
        bool isFrozen = false;
    };

    void prepare (double sampleRate);
    void reset (const Settings&);

    /** Replaces the played sound. A change of the number of bands has to happen in silence. Call with parts of a
        tick, `within` samples into it. */
    void process (const float* voice, float* left, float* right, const Settings&, int within, int numSamples);

    /** Any thread, for display. */
    float level (int band) const                        { return shown[(std::size_t) band].load (std::memory_order_relaxed); }

private:
    void beginTick (const Settings&);

    double sampleRate = 48000;
    FrequencySmoother low, high, shift;
    LinearSmoother whiten;
    LinearSmoother thaw;                                // 0 while frozen
    bool isDesigned = false;
    BandBank::Design voiceDesign, soundDesign;
    BandBank voiceBank, leftBank, rightBank;
    std::array<Float4, BandBank::maxGroups> envelope, loudness, gain, gainStep;
    float rise = 1, fall = 1;                           // of the voice
    float loudnessRise = 1, loudnessFall = 1;           // of the played sound
    std::array<std::atomic<float>, BandBank::maxBands> shown {};
};
}
