#pragma once

#include "DrumRecipe.h"
#include "dsp/control/Glide.h"
#include "dsp/core/Random.h"
#include "dsp/filter/Svf.h"
#include "dsp/nonlinear/Drive.h"
#include "dsp/synth/VoicePool.h"

namespace daw::dsp::drum
{
/** The last bit of a hit, once it is all but silent. */
inline constexpr double endFadeSeconds = 0.004;

/** One hit. Its recipe is fixed when it starts; only its pitch can still move. */
class DrumVoice
{
public:
    struct Hit
    {
        std::int32_t noteId = 0;
        double pitch = 60;                              // C4 is the drum's natural pitch
        double gain = 1;
        double pan = 0;                                 // -1 to 1
        double width = 0;                               // 0 to 1
        std::uint64_t seed = 1;                         // the same seed makes the same noise
    };

    void start (const Recipe&, const Hit&, double sampleRate);
    void glideTo (double pitch, std::int64_t samples)   { glide.glideTo (pitch, samples, 0.0); }
    void fadeOut (int samples)                          { fade.start (samples); }
    void kill()                                         { active = false; fade.reset(); }

    /** Adds to the output. */
    void render (float* left, float* right, int numSamples, double bend);

    bool isActive() const                               { return active; }
    bool isFading() const                               { return fade.isActive(); }
    bool isReleased() const                             { return false; }
    float level() const                                 { return (float) loudest; }
    std::int32_t noteId() const                         { return id; }

private:
    /** Middle and side, so that narrowing the sound never thins the middle. */
    struct Pair { double middle = 0, side = 0; };

    struct Partial { double hz = 0, phase = 0, increment = 0, step = 0, level = 0, decay = 0; bool sweeps = true; };
    struct Square  { double hz = 0, phase = 0, increment = 0; };

    /** A low cut and a high cut for both channels. */
    struct Band
    {
        Svf::Coefficients lowCut, highCut;
        std::array<Svf, 2> low, high;

        Pair process (Pair);
    };

    struct Noise
    {
        Band band;
        double gain = 0, level = 0, decay = 0, shortDecay = 0, risen = 0, rise = 1;
        int strikesLeft = 0, untilStrike = 0, spacing = 0;

        bool hasEnded() const                           { return strikesLeft == 0 && level < silence; }
        double nextLevel();
    };

    void beginStep (double bend);
    double nextSkin();
    Pair nextNoise();
    Pair nextMetal();

    std::int32_t id = 0;
    double sampleRate = 48000, gainLeft = 1, gainRight = 1, width = 0;
    std::array<Partial, 4> partials;
    std::array<Noise, 2> noises;
    std::array<Square, 6> squares;
    int numPartials = 0, numNoises = 0, numSquares = 0;
    Band metalBand;
    Svf metalLowCut, metalLowCutSide;                   // the second half of a steeper slope
    double metalLevel = 0, metalDecay = 0, strikeLevel = 0, strikeDecay = 0;

    std::array<double, 2> sweepLevels {}, sweepDecays {};
    Glide glide;
    int holdLeft = 0, stepLeft = 0;
    double loudest = 0;
    Random random;
    std::array<Drive, 2> drives;
    double driveAmount = 0;
    bool isMono = false;                                // once only the skin is left
    FadeOut fade;
    bool active = false;
};
}
