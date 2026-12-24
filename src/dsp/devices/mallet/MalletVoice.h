#pragma once

#include "dsp/devices/mallet/MalletModels.h"
#include "dsp/struck/KeyedVoices.h"
#include "dsp/struck/ModeBank.h"
#include "dsp/struck/NoiseBurst.h"

namespace daw::dsp::mallet
{
/** What a voice needs to know. Everything but the rate and the model is smoothed by the device. */
struct Context
{
    double voiceRate = 96000;
    int samplesPerTick = 64;                    // at that rate
    int model = 0;
    bool isRinging = true;
    float hardness = 0.5f, position = 0.4f, noise = 0.3f, decay = 1, tone = 0.5f, stiffness = 0.5f;
    float releaseSeconds = 0.25f, dynamics = 0.8f, touch = 0, width = 0.4f, shift = 0;
    float motorGain = 1, motorStep = 0;         // of the tubes, and how it moves with each sample
};

/** One bar, bell or string: a set of modes that a mallet or finger sets off. */
class MalletVoice final : public struck::KeyedVoice
{
public:
    bool canGoOn (const Context& c) const       { return model == c.model; }
    void strike (const Context&, bool isRinging);
    void letGo (const Context&, float)          {}
    void tick (const Context&);
    void render (const Context&, struck::Piece&, int samples);
    float level() const override                { return loudness; }

private:
    static constexpr int maxModes = 96, twins = 12;     // the first of a string swing in two directions

    /** What a mode was given when it was struck. The rest follows from the settings at each tick. */
    struct Partial
    {
        double ratio = 1, offsetHz = 0;
        float push = 0, seconds = 1;
    };

    void layOutList (const Build&, const Context&, double push);
    void layOutString (const Build&, const Context&, double push);
    void add (const Partial&);

    struck::ModeBank<maxModes> modes;
    std::array<Partial, (std::size_t) maxModes> partials;
    int numPartials = 0, numSounding = 0;
    struck::ContactPulse mallet;
    struck::NoiseBurst knock;
    int model = 0;

    float strength = 0, loudness = 0;
    double damping = 0;
    struct Moving { float value = 0, step = 0; };
    static void aim (Moving&, float target, int samples, bool isFirst);
    Moving left, right;
    bool isFirst = true;
};
}
