#pragma once

#include "dsp/core/Random.h"
#include "dsp/synth/OscillatorKernel.h"
#include "dsp/synth/Wavetable.h"
#include <array>

namespace daw::dsp
{
/** A wavetable oscillator with up to sixteen detuned copies of itself.

    Settings change at control rate: setTarget() heads for new ones over a number of samples,
    and render() moves there in straight lines. */
class UnisonOscillator
{
public:
    static constexpr int maxCopies = 16;

    /** What can't be ramped. The owner crossfades between two oscillators to change it. */
    struct Config
    {
        const Wavetable* table = nullptr;
        Warp warp = Warp::off;
        int copies = 1;

        bool operator== (const Config&) const = default;
    };

    /** How the copies differ. Shares are 0 to 1. */
    struct Spread
    {
        float detuneCents = 0;                  // of the outermost copies
        float detuneCurve = 1;
        float blend = 0.75f;                    // 0 is the centre only, 0.75 all alike, 1 the sides only
        float stereo = 0;
        float position = 0, warp = 0;

        bool operator== (const Spread&) const = default;
    };

    struct Target
    {
        double hz = 440;
        float gainLeft = 1, gainRight = 1;
        float position = 0, warp = 0;           // 0 to 1
        Spread spread {};

        /** How far the bandwidth will be widened by modulation from outside, 1 for not at all. */
        double bandwidth = 1;
    };

    /** Starts every copy at the given phase plus a random part, both in cycles. */
    void start (const Config&, float phase, float randomAmount, Random&);

    /** Takes over the phases of another oscillator, so that the two can be crossfaded. */
    void startFrom (const UnisonOscillator& other, const Config&, Random&);

    /** The first call after starting jumps. Say whether the previous ramp was played to its
        end. Harmonics that would pass limitHz are left out. */
    void setTarget (const Target&, double sampleRate, double limitHz, int samples, bool hasArrived);

    /** Adds to the output and moves on. */
    void render (const OscillatorOutput&, OscillatorKernel);

    /** Adds one undetuned copy to the left output, without moving on. For modulating others. */
    void renderCentre (const OscillatorOutput&, float gain, float gainStep, OscillatorKernel) const;

    /** Moves on in silence. */
    void skip (int samples);

    const Config& config() const        { return settings; }

    /** The undetuned phase increment. */
    std::uint32_t increment() const     { return copies[centre()].increment; }

    /** How much it changes with every sample until the ramp ends. */
    std::int32_t incrementStep() const  { return copies[centre()].incrementStep; }

private:
    using Copy = OscillatorPass;

    void updateSpread (const Spread&);

    // An even number of copies has none at the centre, so a silent one is kept after them.
    std::size_t centre() const          { return settings.copies % 2 == 1 ? 0 : (std::size_t) settings.copies; }
    std::size_t numKept() const         { return (std::size_t) settings.copies + (centre() == 0 ? 0 : 1); }

    Config settings;
    std::array<Copy, maxCopies + 1> copies {};

    // Where the ramps end.
    std::array<Copy, maxCopies + 1> targets {};

    // Copies' own differences from the centre, from the spread.
    std::array<float, maxCopies + 1> ratio {}, left {}, right {}, offset {};
    Spread spread {};

    // While the bandwidth changes, the old table level fades out under the new one.
    std::array<float, maxCopies + 1> fadingLeft {}, fadingRight {}, fadingLeftStep {}, fadingRightStep {};
    int level = 0, fadingLevel = -1;

    Target lastTarget {};
    bool hasStarted = false, isSteady = false;
};
}
