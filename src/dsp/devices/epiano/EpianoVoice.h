#pragma once

#include "dsp/devices/epiano/EpianoParameters.h"
#include "dsp/struck/KeyedVoices.h"
#include "dsp/struck/ModeBank.h"
#include "dsp/struck/NoiseBurst.h"

namespace daw::dsp::epiano
{
/** What a voice needs to know. Everything but the rates is smoothed by the device. */
struct Context
{
    double voiceRate = 96000;
    int samplesPerTick = 64;                    // at that rate
    Model model = Model::tine;
    float hardness = 0.5f, bell = 0.5f, wear = 0, position = 0.45f, distance = 0.5f, decay = 1, damperSeconds = 0.13f;
    float damperNoise = 0.3f, keyNoise = 0.25f, dynamics = 0.65f, touch = 0, width = 0;
    float shift = 0, stretch = 0;               // semitones, and the share of the usual stretch
};

/** One key: a hammer strikes a tine or reed, whose end moves before a pickup. The tine is a bar fixed at
    one end, with modes far apart. What the pickup makes of the movement isn't in proportion to it, and
    that, much more than the bar, is where the overtones of a held note come from. */
class EpianoVoice final : public struck::KeyedVoice
{
public:
    bool canGoOn (const Context& c) const       { return model == c.model; }
    void strike (const Context&, bool isRinging);
    void letGo (const Context&, float velocity);
    void tick (const Context&);
    void render (const Context&, struck::Piece&, int samples);
    float level() const override                { return loudness; }

private:
    static constexpr int numModes = 4;          // the first and its double from the tone bar, and two high ones

    /** The magnetic field that a tine cuts through, or the charge between a reed and its frame. */
    float fluxAt (float displacement) const;

    struck::ModeBank<numModes> modes;
    std::array<double, numModes> pushes {};
    struck::ContactPulse hammer;
    struck::NoiseBurst knock, thud;
    Model model = Model::tine;                  // that it was struck with

    float strength = 0, loudness = 0;
    float ownTune = 0, ownTone = 0, ownLevel = 1;       // what sets this key apart, from -1 to 1
    double damping = 0;                         // 0 while held, rising to 1 as the felt comes down
    double releaseScale = 1;

    struct Moving { float value = 0, step = 0, target = 0; };
    static void aim (Moving&, float target, int samples, bool isFirst);
    Moving offset, reach, scale;                // of the pickup
    Moving left, right;
    float lastFlux = 0, blocked = 0;
    bool isFirst = true;
    double highPass = 0;
};
}
