#pragma once

#include "dsp/devices/fm/FmGraph.h"
#include "dsp/devices/fm/FmKernel.h"
#include "dsp/devices/fm/FmWaves.h"
#include "dsp/synth/UnisonLayout.h"

namespace daw::dsp::fm
{
/** What the voices share. The synth writes the settings before each control tick, and each voice in turn
    uses the room for signals. */
struct SharedState
{
    struct Operator
    {
        bool isOn = false;
        int wave = 0;
        Tuning tuning = Tuning::ratio;
        std::array<bool, numBuses> toBus {};
    };

    std::array<Operator, numOperators> operators;
    Kernels kernels;

    struct Scratch
    {
        std::array<std::array<Signal, maxCopies>, numOperators> output, offset;
        std::array<Signal, numOperators> amplitude;
    };

    Scratch scratch;
};

/** A switch that takes a moment to move from one side to the other. */
struct FadedSwitch
{
    Ramp ramp;

    void aim (bool isOn, int samples, float largestStep, bool isFirst, bool hasArrived);
    bool isOff() const                          { return ramp.value == 0.0f && ramp.target == 0.0f; }
};

/** The raw sound of a voice: operators that turn each other's phase, each with its own envelope. */
class FmSound final : public VoiceSound
{
public:
    explicit FmSound (std::shared_ptr<SharedState> s) : owner (std::move (s)), shared (*owner) {}

    void start (const VoiceContext&, Random&) override;
    void retrigger() override;
    void release() override;
    void setTarget (const VoiceContext&, const Target&) override;
    void render (const VoiceContext&, VoiceBuffers&, int samples) override;
    void finishPiece (int samples) override;
    void stop() override                        {}
    bool isSilent() const override              { return isQuiet; }
    bool hasEnded() const override              { return isOver; }
    float level() const override;

private:
    struct Operator
    {
        std::array<std::uint32_t, maxCopies> phase {}, increment {}, nextIncrement {};
        std::array<std::int32_t, maxCopies> incrementStep {};
        double hz = 440;

        Envelope envelope;
        EnvelopeSettings settings;
        LevelGain level, start, knee, sustain;
        FadedSwitch power;
        bool isAwake = false;                   // one that is off costs nothing
        Ramp gain, left, right;
        std::array<FadedSwitch, numBuses> bus;

        WaveFade wave;
        int waveIndex = -1, tableLevel = 0;
        alignas (32) float last[maxCopies], beforeLast[maxCopies];

        // Noise holds random values and draws straight lines between them.
        Random random;
        std::array<float, 2> noise {};
        FadedSwitch noiseShare;
        double noisePosition = 0;
    };

    // Where everything should be (FmSound.cpp)
    void moveRamps();
    void updateUnison (const VoiceContext&, const Target&, float largestStep);
    void updateOperator (const VoiceContext&, const Target&, int index, float largestStep);
    void updateEnvelope (const VoiceContext&, const Target&, int index, bool isFirst);
    void updateModulation (const VoiceContext&, const Target&);
    void updateWave (int index, double width, double limit, int samples, float largestStep, bool isFirst);
    void startPhases (const VoiceContext&, double noteHz, Random&);
    float peakOf (const Operator&) const;

    void updateGraph();

    // Keeping it clean (FmBandwidth.cpp)
    double limitFor (const VoiceContext&, int index) const;

    /** How far up the spectrum of a pure sine in place of each operator would reach, and the most that its
        waveform may add to that, both in Hz. */
    struct Bandwidths
    {
        std::array<double, numOperators> widths, limits;
    };

    /** Holds back modulation whose sidebands would fold back into what one hears. */
    Bandwidths limitModulation (const VoiceContext&, bool isFirst);

    // Making it (FmRender.cpp)
    void renderAmplitude (int index, int samples);
    const float* renderOffset (int index, int copy, std::uint8_t inputs, int voiceSamples);
    void renderSingle (int index, int voiceSamples);
    void addNoise (int index, int voiceSamples);
    void renderLoop (const Graph::Step&, int voiceSamples);
    void addToBuses (int index, VoiceBuffers&, int voiceSamples);

    /** Nothing can modulate it then. */
    bool isNoise (int index) const              { return shared.operators[(std::size_t) index].wave == wave::noise || ! operators[(std::size_t) index].noiseShare.isOff(); }

    const std::shared_ptr<SharedState> owner;
    SharedState& shared;

    std::array<Operator, numOperators> operators;
    std::array<std::array<Ramp, numOperators>, numOperators> modulation;    // [to][by], in cycles
    Graph::Inputs inputs {};
    std::uint8_t heard = 0, wasHeard = 0;       // now, and at any time in this note
    Graph graph;
    int played = 0, oversampling = 1;           // of the current ramps, in the voices' samples
    bool wasRendered = false, isQuiet = false, isOver = false;
    bool mustRetrigger = false, mustRelease = false, isReleased = false;

    UnisonLayout layout;
    UnisonSpread spread;
    int laidOut = 0, numCopies = 1;
    std::array<Ramp, maxCopies> copyLeft, copyRight;
};
}
