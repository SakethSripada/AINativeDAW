#pragma once

#include "dsp/core/Math.h"
#include <cstdint>

namespace daw::dsp
{
/** Attack, hold, decay, sustain and release with the curves of an analogue envelope: each
    stage heads exponentially for a point just past its goal, and ends exactly on the goal.
    A stage started part of the way takes proportionally less time. */
class Envelope
{
public:
    struct Settings
    {
        float attack = 0, hold = 0, decay = 0, release = 0;     // seconds
        float sustain = 1;
    };

    /** Precomputed from Settings, shared by all voices, and safe to swap while they sound. */
    struct Coefficients
    {
        double attack = 1, decay = 1, release = 1;
        double sustain = 1;
        int hold = 0;

        static Coefficients from (const Settings& s, double sampleRate)
        {
            // Reaching the goal in n steps, from one full range away, means the distance to the
            // overshoot point shrinks from 1 + overshoot to overshoot.
            const auto rate = [&] (float seconds, double overshoot)
            {
                const double samples = seconds * sampleRate;
                return samples < 1.0 ? 1.0 : 1.0 - std::pow (overshoot / (1.0 + overshoot), 1.0 / samples);
            };

            return { rate (s.attack, attackOvershoot), rate (s.decay, fallOvershoot), rate (s.release, fallOvershoot),
                     s.sustain, (int) std::lround (s.hold * sampleRate) };
        }
    };

    enum class Stage : std::uint8_t { idle, attack, hold, decay, sustain, release };

    /** Starts the attack from the current level, so restarting never jumps. */
    void start()                    { stage = Stage::attack; }
    void release()                  { if (stage != Stage::idle) stage = Stage::release; }
    void reset()                    { stage = Stage::idle; level = 0; }

    Stage currentStage() const      { return stage; }
    bool isActive() const           { return stage != Stage::idle; }
    double value() const            { return level; }

    double next (const Coefficients& c)
    {
        switch (stage)
        {
            case Stage::idle:
                return 0;

            case Stage::attack:
                level += (1.0 + attackOvershoot - level) * c.attack;

                if (level >= 1.0 - 1.0e-9)
                {
                    level = 1.0;
                    held = 0;
                    stage = c.hold > 0 ? Stage::hold : Stage::decay;
                }
                break;

            case Stage::hold:
                if (++held >= c.hold)
                    stage = Stage::decay;
                break;

            case Stage::decay:
                fall (c.sustain, c.decay);

                if (level == c.sustain)
                    stage = c.sustain > 0.0 ? Stage::sustain : Stage::idle;
                break;

            case Stage::sustain:
                // The sustain level can be automated, so follow it at a rate that doesn't click.
                level += std::clamp (c.sustain - level, -maxSustainStep, maxSustainStep);

                if (level == 0.0)
                    stage = Stage::idle;
                break;

            case Stage::release:
                fall (0.0, c.release);

                if (level == 0.0)
                    stage = Stage::idle;
                break;
        }

        return level;
    }

private:
    void fall (double goal, double coefficient)
    {
        // A raised sustain level can leave the decay below its goal.
        if (level < goal)
        {
            level = std::min (goal, level + maxSustainStep);
            return;
        }

        level += (goal - fallOvershoot - level) * coefficient;

        if (level <= goal + 1.0e-9)
            level = goal;
    }

    static constexpr double attackOvershoot = 0.3;
    static constexpr double fallOvershoot = 0.001;          // a fall covers 60 dB in its time
    static constexpr double maxSustainStep = 0.001;

    Stage stage = Stage::idle;
    double level = 0;
    int held = 0;
};
}
