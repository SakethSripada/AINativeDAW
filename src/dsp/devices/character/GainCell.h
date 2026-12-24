#pragma once

#include "dsp/core/Math.h"
#include "dsp/devices/character/CharacterParameters.h"

namespace daw::dsp
{
/** The part of a compressor that turns the level down, after four kinds of circuit.

    All of them listen to their own output, as the old ones do. That makes them react to the ratio: the
    higher it is, the faster they turn down. The loop is solved exactly for each sample, so the
    fastest attack at the highest ratio is still stable. */
class GainCell
{
public:
    struct Settings
    {
        CharacterParameters::Model model = CharacterParameters::optical;
        double thresholdDb = -18, ratio = 4;            // the threshold is only for reductionFor()
        double attack = 0.4, release = 0.4;             // 0 to 1, over the range of the model
        bool isReleaseAutomatic = false;
    };

    /** The times that it takes to get 63 % of the way, in seconds. A higher ratio turns down faster. */
    static double attackSeconds (const Settings&);
    static double releaseSeconds (const Settings&);

    /** How much a steady sound at a level is turned down in the end, in dB. */
    static double reductionFor (double levelDb, const Settings&);

    void prepare (double sampleRate)                    { rate = sampleRate; set (settings); reset(); }
    void reset()                                        { curve = goal; fast = slow = reduction = 0; }
    void set (const Settings&);

    /** Moves to where a sound this far over the threshold ends up. */
    void settle (double overDb);

    /** The reduction in dB, not negative, for how far the sound that comes in is over the threshold.
        Whoever calls this can move the threshold as smoothly as it likes. */
    double next (double overDb);

private:
    struct Curve { double slope, kneeDb; };
    static Curve curveFor (const Settings&);
    static double settledFor (double overDb, const Curve&);

    /** The reduction for a level at the output, over the threshold: 0 below the knee, then more and more, then a straight line. */
    double wantedFor (double overDb) const;

    Settings settings;
    Curve curve { 3, 6 }, goal { 3, 6 };                // the curve glides to its goal
    double rate = 48000, attackCoefficient = 1, releaseCoefficient = 1, slowUp = 1, slowDown = 1, slowShare = 0, glide = 1;
    double fast = 0, slow = 0, reduction = 0;
};
}
