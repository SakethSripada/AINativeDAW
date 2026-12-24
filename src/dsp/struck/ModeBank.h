#pragma once

#include "dsp/core/Math.h"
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
    static constexpr int numModes = size;

    void clear()
    {
        for (auto* each : { &a, &b, &re, &im, &drive }) each->fill (0.0f);
    }

    /** `push` is how much of the force gets into it. One that is above the band, or never stops, is left out. */
    void set (int mode, double hz, double seconds, double push, double sampleRate)
    {
        const auto m = (std::size_t) mode;
        if (hz >= highestShare * sampleRate || seconds <= 0.0) push = seconds = 0.0;
        const double length = seconds > 0.0 ? std::exp (-silence / (seconds * sampleRate)) : 0.0, angle = twoPi * hz / sampleRate;
        a[m] = (float) (length * std::cos (angle));
        b[m] = (float) (length * std::sin (angle));
        drive[m] = (float) push;
    }

    /** One sample. Afterward `im` has where each mode is. */
    void step (float force)
    {
        for (std::size_t m = 0; m < (std::size_t) size; ++m)
        {
            const float x = re[m] + drive[m] * force, y = im[m];
            re[m] = a[m] * x - b[m] * y;
            im[m] = b[m] * x + a[m] * y;
        }
    }

    float sum (const std::array<float, (std::size_t) size>& weights) const
    {
        float total = 0;
        for (std::size_t m = 0; m < (std::size_t) size; ++m) total += im[m] * weights[m];
        return total;
    }

    /** How far a mode swings now. */
    float swing (int mode) const        { return std::hypot (re[(std::size_t) mode], im[(std::size_t) mode]); }

    static constexpr double highestShare = 0.45;

private:
    static constexpr double silence = 6.9078;           // 60 dB
    alignas (32) std::array<float, (std::size_t) size> a {}, b {}, re {}, im {}, drive {};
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
