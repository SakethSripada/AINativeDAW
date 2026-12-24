#pragma once

#include "DeviceTests.h"
#include "../Distributions.h"
#include "dsp/core/Kaiser.h"
#include "dsp/filter/Svf.h"
#include <array>

/** A singer whose pitch and vowels are known exactly: pulses at the times where the pitch puts them,
    through the resonances of a throat, with breath, consonants, vibrato and glides. */
namespace daw::dsp::test
{
struct Vowel
{
    std::array<double, 4> formants;                     // hertz
};

inline constexpr Vowel vowelAh { { 700, 1220, 2600, 3500 } }, vowelEe { { 300, 2300, 3000, 3700 } }, vowelOo { { 320, 800, 2250, 3300 } };

struct SungNote
{
    double start, length;                               // seconds
    double pitch;                                       // semitones
    double glideFrom = 0;                               // semitones away from the pitch, over the first 120 ms
    double vibratoCents = 0, vibratoHz = 5.5;
    Vowel vowel = vowelAh;
    bool startsWithS = false;                           // a hiss in the 90 ms before
};

struct Sung
{
    Stereo audio { 0 };
    std::vector<double> hertz;                          // for each sample, 0 where there is no pitch
};

struct Singer
{
    double sampleRate = 48000, level = 0.25;
    double breathDb = -45;                              // noise beside the voice, against its level
    double jitterCents = 0;                             // of single pulses
    double formantScale = 1;
    unsigned seed = 5;                                  // of the breath and the jitter

    Sung sing (std::span<const SungNote> notes, double seconds) const
    {
        const auto length = (std::size_t) (seconds * sampleRate);
        Sung sung { Stereo (length), std::vector<double> (length) };
        std::vector<double> source (length + 64), voice (length);
        std::mt19937 random (seed);

        for (auto& note : notes)
        {
            std::fill (source.begin(), source.end(), 0.0);
            const auto first = (std::size_t) (note.start * sampleRate), end = std::min (length, first + (std::size_t) (note.length * sampleRate));
            double phase = 0.5, jitter = 0;

            for (auto n = first; n < end; ++n)
            {
                const double t = (double) (n - first) / sampleRate;
                const double glide = note.glideFrom * (t < 0.12 ? 0.5 + 0.5 * std::cos (pi * t / 0.12) : 0.0);
                const double vibrato = 0.01 * note.vibratoCents * std::min (1.0, t / 0.3) * std::sin (twoPi * note.vibratoHz * t);
                const double hertz = 440.0 * std::exp2 ((note.pitch + glide + vibrato + 0.01 * jitter - 69.0) / 12.0);
                sung.hertz[n] = hertz;
                const double step = hertz / sampleRate;
                phase += step;

                if (phase >= 1.0)
                {
                    phase -= 1.0;
                    addPulse (source, (double) n - phase / step, std::sqrt (sampleRate / hertz));
                    jitter = jitterCents * daw::test::normal (random);
                }
            }

            addVoiced (source, voice, note, first, end);
            if (note.startsWithS) addHiss (voice, first, random);
        }

        double sum = 0, count = 0;
        for (auto x : voice) if (x != 0.0) { sum += x * x; ++count; }
        const double gain = level / std::sqrt (sum / std::max (1.0, count)), breath = level * std::pow (10.0, breathDb / 20.0);
        for (std::size_t n = 0; n < length; ++n)
            sung.audio.left[n] = sung.audio.right[n] = (float) (voice[n] * gain + breath * daw::test::normal (random));

        return sung;
    }

private:
    /** A pulse between two samples, without aliases. */
    static void addPulse (std::vector<double>& to, double at, double size)
    {
        const auto whole = (long) std::floor (at);
        for (long i = whole - 15; i <= whole + 16; ++i)
            if (i >= 0 && i < (long) to.size())
                to[(std::size_t) i] += size * sinc (0.92 * ((double) i - at)) * kaiserWindow (((double) i - at) / 16.5, 7.0);
    }

    void addVoiced (const std::vector<double>& source, std::vector<double>& voice, const SungNote& note, std::size_t first, std::size_t end) const
    {
        // The throat closes over 12 dB per octave, and the lips give back 6.
        Svf glottis, lips;
        const auto tilt = Svf::Coefficients::lowPass (220, 0.5, sampleRate), radiation = Svf::Coefficients::highPass (900, 0.5, sampleRate);
        std::array<Svf, 4> mouth;
        std::array<Svf::Coefficients, 4> shape;
        constexpr std::array<double, 4> width { 70, 90, 130, 200 }, gains { 1.0, 0.6, 0.35, 0.2 };
        for (std::size_t i = 0; i < 4; ++i)
            shape[i] = Svf::Coefficients::bandPass (note.vowel.formants[i] * formantScale, note.vowel.formants[i] / width[i], sampleRate);

        const double fade = 0.02 * sampleRate;
        for (auto n = first; n < std::min (voice.size(), end + (std::size_t) (0.03 * sampleRate)); ++n)
        {
            const double pulse = glottis.process (source[n], tilt);
            const double x = pulse + 4.0 * lips.process (pulse, radiation);
            double y = 0;
            for (std::size_t i = 0; i < 4; ++i) y += (i % 2 == 0 ? gains[i] : -gains[i]) * mouth[i].process (x, shape[i]);
            const double rise = std::min (1.0, (double) (n - first) / fade), fall = n < end ? std::min (1.0, (double) (end - n) / fade) : 0.0;
            voice[n] += y * std::min (rise, fall);
        }
    }

    void addHiss (std::vector<double>& voice, std::size_t noteStart, std::mt19937& random) const
    {
        Svf high;
        const auto shape = Svf::Coefficients::highPass (5500, 1.0, sampleRate);
        const auto length = (std::size_t) (0.09 * sampleRate), first = noteStart > length ? noteStart - length : 0;
        for (auto n = first; n < noteStart; ++n)
            voice[n] += 0.04 * high.process (daw::test::normal (random), shape) * std::sin (pi * (double) (n - first) / (double) length);
    }
};

inline double centsBetween (double hertz, double reference)     { return 1200.0 * std::log2 (hertz / reference); }
}
