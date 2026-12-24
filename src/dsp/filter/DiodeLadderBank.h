#pragma once

#include "dsp/core/Simd.h"

namespace daw::dsp::inline DAW_SIMD_NAMESPACE
{
/** Eight low-pass ladders side by side whose four stages load each other, as they do when diodes
    stand between the capacitors. The knee is softer than that of LadderBank, and the resonance
    comes later and squelches.

    In units of the stage's own rate the stages follow
        y1' = u - 2 y1 + y2,  y2' = y1 - 2 y2 + y3,  y3' = y2 - 2 y3 + y4,  y4' = y3 - y4
    with u = f (x - k y4) and f the saturation v / sqrt (1 + v^2). The feedback turns the phase by
    half a cycle where w^2 = 10 / 7, and oscillation starts there at k = 15 w^2 - w^4 - 1. Both the
    chain and the feedback are solved within the sample, so the whistle is in tune. */
struct DiodeLadderBank
{
    /** The whistle's frequency over the stages' rate, and the feedback that starts it. */
    static constexpr float whistleRatio = 1.19522861f, whistleFeedback = 18.3877551f;

    struct Coefficients
    {
        Float8 g, feedback, a1, a2, a3, a4, loop, inverse;

        /** The gain is tan (pi hz / rate) / whistleRatio. */
        void set (Float8 gain, Float8 k)
        {
            const Float8 one (1.0f), squared = gain * gain, both = mulAdd (gain, Float8 (2.0f), one);
            g = gain;
            feedback = k;
            a4 = one / (one + gain);
            a3 = one / (both - squared * a4);
            a2 = one / (both - squared * a3);
            a1 = one / (both - squared * a2);
            loop = k * squared * squared * a1 * a2 * a3 * a4;
            inverse = one / (one + loop);
        }
    };

    struct Taps
    {
        Float8 y1, y2, y3, y4;
    };

    Float8 s1 = 0.0f, s2 = 0.0f, s3 = 0.0f, s4 = 0.0f;

    Taps process (Float8 x, const Coefficients& c)
    {
        // What each stage holds, together with what reaches it from the ones after it.
        const Float8 one (1.0f), h4 = s4;
        const Float8 h3 = mulAdd (c.g * c.a4, h4, s3), h2 = mulAdd (c.g * c.a3, h3, s2), h1 = mulAdd (c.g * c.a2, h2, s1);

        const auto stages = [&] (Float8 u)
        {
            Taps t;
            t.y1 = c.a1 * mulAdd (c.g, u, h1);
            t.y2 = c.a2 * mulAdd (c.g, t.y1, h2);
            t.y3 = c.a3 * mulAdd (c.g, t.y2, h3);
            t.y4 = c.a4 * mulAdd (c.g, t.y3, h4);
            return t;
        };

        // The same equation as in LadderBank, and the same way to its solution.
        const Float8 target = x - c.feedback * stages (0.0f).y4;
        Float8 v = copySign (max (abs (target) * c.inverse, abs (target) - c.loop), target);

        for (int i = 0; i < 2; ++i)
        {
            const Float8 r = inverseSqrt (mulAdd (v, v, one));
            const Float8 error = mulAdd (c.loop * v, r, v - target);
            v = v - error / mulAdd (c.loop * r, r * r, one);
        }

        const Taps t = stages (v * inverseSqrt (mulAdd (v, v, one)));
        s1 = t.y1 + t.y1 - s1;
        s2 = t.y2 + t.y2 - s2;
        s3 = t.y3 + t.y3 - s3;
        s4 = t.y4 + t.y4 - s4;
        return t;
    }
};
}
