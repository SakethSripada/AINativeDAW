#pragma once

#include "dsp/dynamics/LoudnessMeter.h"
#include "dsp/dynamics/TruePeak.h"
#include <tracktion_engine/tracktion_engine.h>

namespace daw
{
/** Measures the song that is heard. The stage that each project ends with gives it the sound. Values may be read from any thread. */
class OutputLoudness
{
public:
    /** There is one for each engine, kept for as long as somebody holds it. */
    static std::shared_ptr<OutputLoudness> of (tracktion::Engine&);

    void prepare (double sampleRate);
    void process (const float* left, const float* right, int numSamples);

    /** Integrated loudness, range and true peak begin again. Any thread. */
    void restart()                  { shouldRestart = true; }

    float shortTerm() const         { return loudness.shortTerm(); }
    float integrated() const        { return loudness.integrated(); }
    float range() const             { return loudness.range(); }
    float truePeak() const          { return highest.load (std::memory_order_relaxed); }     // dBTP

private:
    dsp::LoudnessMeter loudness;
    std::array<dsp::TruePeakDetector, 2> detectors;
    float highestGain = 0.0f;                                                                // audio thread
    std::atomic<float> highest { -100.0f };
    std::atomic<bool> shouldRestart { false };
};
}
