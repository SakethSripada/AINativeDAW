#pragma once

#include "dsp/core/Math.h"
#include "dsp/core/Simd.h"
#include <array>

namespace daw::dsp::struck
{
/** Ways in which something struck vibrates, each a pure tone that dies away by itself. A force from
    outside sets them off. The tones can be retuned and damped while they sound without a jump, because
    only the angle and the length of the next step change. */
template <int size>
class ModeBank
{
public:
    static_assert (size % 4 == 0);

    void clear()
    {
        for (auto* each : { &a, &b, &re, &im, &drive }) each->fill (0.0f);
        used = 0;
    }

    /** Only the first ones take part. Those beyond are silent. */
    void use (int numModes)
    {
        const int wanted = std::min (size, (numModes + 3) & ~3);
        for (auto* each : { &a, &b, &re, &im, &drive }) std::fill (each->begin() + std::min (used, wanted), each->end(), 0.0f);
        used = wanted;
    }

    int numUsed() const                 { return used; }

    /** `push` is how much of the force gets into it. One that is above the band, or never sounds, is left out. */
    void set (int mode, double hz, double seconds, double push, double sampleRate)
    {
        const auto m = (std::size_t) mode;
        if (hz >= highestShare * sampleRate || seconds <= 0.0) push = seconds = 0.0;
        const double length = seconds > 0.0 ? std::exp (-silence / (seconds * sampleRate)) : 0.0, angle = twoPi * hz / sampleRate;
        a[m] = (float) (length * std::cos (angle));
        b[m] = (float) (length * std::sin (angle));
        drive[m] = (float) push;
    }

    /** Where they all are together after one sample. */
    float step (float force)            { return stepWith (force, [] (Float4 y, int) { return y; }); }

    /** The same with the first two at other levels than the rest. */
    float step (float force, float first, float second, float rest)
    {
        const Float4 low (first, second, rest, rest), others (rest);
        return stepWith (force, [=] (Float4 y, int m) { return y * (m == 0 ? low : others); });
    }

    /** How far a mode swings now. */
    float swing (int mode) const        { return std::hypot (re[(std::size_t) mode], im[(std::size_t) mode]); }

    static constexpr double highestShare = 0.45;

private:
    static constexpr double silence = 6.9078;           // 60 dB

    template <typename Weigh>
    float stepWith (float force, Weigh&& weigh)
    {
        const Float4 push (force);
        Float4 total (0.0f);

        for (int m = 0; m < used; m += 4)
        {
            const Float4 x = Float4::load (re.data() + m) + Float4::load (drive.data() + m) * push, y = Float4::load (im.data() + m);
            const Float4 cosine = Float4::load (a.data() + m), sine = Float4::load (b.data() + m), next = sine * x + cosine * y;
            (cosine * x - sine * y).store (re.data() + m);
            next.store (im.data() + m);
            total = total + weigh (next, m);
        }

        alignas (16) float sums[4];
        total.store (sums);
        return sums[0] + sums[1] + sums[2] + sums[3];
    }

    using Values = std::array<float, (std::size_t) size>;
    alignas (32) Values a {}, b {}, re {}, im {}, drive {};
    int used = 0;
};

/** The push of a hammer or mallet as long as the two touch. A hard or fast one is shorter, which gets
    more into the high modes. It rises a little faster than it falls, or some modes would get nothing. */
class ContactPulse
{
public:
    void start (double seconds, double strength, double sampleRate)
    {
        length = std::max (2.0, seconds * sampleRate);
        gain = (float) (0.5 * pi * strength / length);
        position = 0;
    }

    void stop()                         { position = length = 0; }
    bool isActive() const               { return position < length; }

    float next()
    {
        if (position >= length) return 0;
        const double angle = pi * position / length, s = std::sin (angle) * (1.0 + 2.0 * lean * std::cos (angle));
        position += 1.0;
        return gain * (float) s;
    }

    /** What a tone gets from a pulse of strength 1, beside one that lasts no time at all. */
    static double reach (double hz, double seconds)
    {
        const double x = hz * seconds;
        const double even = std::abs (x - 0.5) < 1.0e-4 ? pi / 4.0 : std::cos (pi * x) / (1.0 - 4.0 * x * x);
        const double odd = 0.5 * lean * (std::abs (x - 1.0) < 1.0e-4 ? pi / 2.0 : std::sin (pi * x) / (1.0 - x * x));
        return std::hypot (even, odd);
    }

private:
    static constexpr double lean = 0.3;
    double position = 0, length = 0;
    float gain = 0;
};
}
