#pragma once

#include "dsp/control/Curve.h"
#include <algorithm>
#include <cstdint>

namespace daw::dsp
{
/** Stage lengths are in samples, levels from 0 to 1. Bends are those of exponentialCurve(). */
struct EnvelopeSettings
{
    double delay = 0, attack = 1, hold = 0, decay = 1, sustain = 1, release = 1;
    double attackBend = 0, decayBend = 5;

    /** Per sample; how quickly the level follows a moving sustain knob. */
    double sustainFollow = 0.005;
};

/** Delay, attack, hold, decay, sustain and release. Every stage starts from the current level,
    so a retrigger or an early release never jumps. The state is small and copyable: copy it
    and advance the copy to look ahead. */
class Envelope
{
public:
    enum class Stage { idle, delay, attack, hold, decay, sustain, release };

    void reset()                            { *this = {}; }
    void start (const EnvelopeSettings&);
    void release (const EnvelopeSettings&);

    /** Moves on by a number of samples. */
    void advance (int samples, const EnvelopeSettings&);

    /** Moves on and writes the level at each sample, starting with the current one. */
    void render (float* output, int samples, const EnvelopeSettings&);

    double level() const                    { return current; }
    Stage stage() const                     { return currentStage; }
    bool isActive() const                   { return currentStage != Stage::idle; }
    bool isRising() const                   { return currentStage == Stage::delay || currentStage == Stage::attack; }

private:
    void enter (Stage, const EnvelopeSettings&);
    void enterNext (const EnvelopeSettings&);
    double lengthOf (Stage, const EnvelopeSettings&) const;
    void followLength (const EnvelopeSettings&);

    Stage currentStage = Stage::idle;
    double current = 0, from = 0, to = 0, bend = 0;
    double position = 0, length = 0;
};
}
