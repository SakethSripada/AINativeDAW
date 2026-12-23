#include "dsp/synth/FactoryTables.h"
#include "dsp/core/Math.h"
#include "dsp/core/Random.h"
#include "dsp/spectral/Fft.h"
#include <functional>

namespace daw::dsp
{
namespace
{
using Spectrum = Wavetable::Spectrum;
using Complex = std::complex<double>;
using Table = std::shared_ptr<const Wavetable>;

constexpr int top = Wavetable::maxHarmonics - 1;
constexpr double saturationLevel = 0.57735;         // RMS of a full-scale saw
constexpr double highestPeak = 1.4;

/** Brings a frame to the loudness of a saw, unless its peaks would then stand too tall. */
void normalise (Spectrum& spectrum)
{
    constexpr int length = 4096;
    AlignedVector bins (length), wave (length);
    double power = 0;

    for (std::size_t h = 1; h < spectrum.size(); ++h)
    {
        power += 2.0 * std::norm (spectrum[h]);
        bins[2 * h] = (float) (length * spectrum[h].real());
        bins[2 * h + 1] = (float) (length * spectrum[h].imag());
    }

    static Fft fft (length);                // only used while the tables are built, by one thread
    fft.inverse (bins.data(), wave.data());
    double peak = 1.0e-9;

    for (float x : wave)
        peak = std::max (peak, (double) std::abs (x));

    const double scale = std::min (saturationLevel / std::sqrt (std::max (power, 1.0e-18)), highestPeak / peak);

    for (auto& c : spectrum)
        c *= scale;
}

/** Builds a table from a function of position (0 to 1), harmonic number and nothing else.
    The result is the amplitude of a sine partial; use a complex value to set its phase. */
Table fromPartials (int frames, const std::function<Complex (double, int)>& partial)
{
    std::vector<Spectrum> spectra;

    for (int f = 0; f < frames; ++f)
    {
        Spectrum spectrum ((std::size_t) top + 1);

        for (int h = 1; h <= top; ++h)
            spectrum[(std::size_t) h] = Complex (0, -0.5) * partial ((double) f / (frames - 1), h);

        normalise (spectrum);
        spectra.push_back (std::move (spectrum));
    }

    return Wavetable::fromSpectra (spectra);
}

/** Builds a table from a waveform, a function of position and phase (both 0 to 1). It is sampled
    finely enough that what folds back lies under the waveform's own upper harmonics. */
Table fromWaveform (int frames, const std::function<double (double, double)>& waveform)
{
    std::vector<Spectrum> spectra;
    std::vector<float> cycle (8192);

    for (int f = 0; f < frames; ++f)
    {
        for (std::size_t i = 0; i < cycle.size(); ++i)
            cycle[i] = (float) waveform ((double) f / (frames - 1), (double) i / (double) cycle.size());

        spectra.push_back (Wavetable::analyse (cycle));
        normalise (spectra.back());
    }

    return Wavetable::fromSpectra (spectra);
}

double sineOf (double cycles)                       { return std::sin (twoPi * cycles); }
double bump (double x, double centre, double width) { return std::exp (-0.5 * (x - centre) * (x - centre) / (width * width)); }

/** Amplitude at a harmonic of a voice singing at 110 Hz with three resonances. */
double formants (int h, const std::array<double, 3>& hertz)
{
    const double f = h * 110.0;
    constexpr double gains[] { 1.0, 0.5, 0.25 };
    double sum = 0.01;

    for (std::size_t i = 0; i < 3; ++i)
        sum += gains[i] * bump (f, hertz[i], 60.0 + 0.06 * hertz[i]);

    return sum / std::sqrt ((double) h);
}

/** Phases scattered by harmonic. Partials that all start together pile up into one tall spike,
    which leaves little room for loudness. The fundamental stays put, so tables line up. */
Complex scattered (double amplitude, int h)
{
    // Not polar (amplitude, ...), which is undefined for the negative amplitudes that some tables have.
    return amplitude * std::polar (1.0, h == 1 ? 0.0 : pi * Random::hash (11, (std::uint64_t) h));
}

Complex basicShape (double position, int h)
{
    const bool isOdd = h % 2 == 1;

    switch ((int) std::lround (position * 3))
    {
        case FactoryTables::saw:        return 1.0 / h;
        case FactoryTables::square:     return isOdd ? 1.0 / h : 0.0;
        case FactoryTables::triangle:   return isOdd ? (h % 4 == 1 ? 1.0 : -1.0) / ((double) h * h) : 0.0;
        default:                        return h == 1 ? 1.0 : 0.0;
    }
}

Complex vowel (double position, int h)
{
    static constexpr std::array<std::array<double, 3>, 5> vowels { {
        { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } } };
    const double x = position * 4;
    const auto from = (std::size_t) std::min (3, (int) x);
    std::array<double, 3> hertz;

    for (std::size_t i = 0; i < 3; ++i)
        hertz[i] = std::lerp (vowels[from][i], vowels[from + 1][i], x - (double) from);

    return formants (h, hertz);
}

Complex drawbar (double position, int h)
{
    constexpr int bars[] { 1, 2, 3, 4, 6, 8, 10, 12, 16 };

    for (int i = 0; i < 9; ++i)
        if (h == bars[i])
            return std::clamp (1.0 + position * 8.0 - i, 0.0, 1.0) / (1.0 + 0.15 * i);

    return 0.0;
}

Complex glass (double position, int h)
{
    // A few widely spaced partials that drift outwards.
    double sum = h == 1 ? 1.0 : 0.0;

    for (int i = 1; i <= 7; ++i)
        sum += bump (h, 1.0 + (i * i * 0.9 + i) * (1.0 + 1.5 * position), 0.35) * std::pow (0.72, i);

    return sum;
}

Complex strings (double position, int h)
{
    const double tilt = 1.6 - 0.8 * position;
    const double body = 1.0 + 1.5 * std::cos (twoPi * std::log2 ((double) h) * 0.9 + 3.0 * position);
    return scattered (std::pow (h, -tilt) * (0.3 + std::abs (body)), h);
}

Complex pulse (double position, int h)
{
    const double width = 0.5 - 0.45 * position;
    return std::sin (pi * h * width) / h * std::polar (1.0, pi * (0.5 - h * width));
}

Complex phaser (double position, int h)
{
    // A saw with three notches that climb together.
    const double octave = std::log2 ((double) h) - 4.0 * position;
    const double comb = 0.5 + 0.5 * std::cos (twoPi * octave / 2.2);
    return (0.02 + comb * comb) / h;
}

double syncedSaw (double position, double phase)
{
    const double slave = phase * (1.0 + 7.0 * position);
    return 1.0 - 2.0 * (slave - std::floor (slave));
}

double growl (double position, double phase)
{
    const double modulator = sineOf (phase * 2.0) + 0.5 * sineOf (phase * 3.0 + 0.25 * position);
    return std::tanh (2.0 * sineOf (phase + modulator * 0.55 * position)) * (0.7 + 0.3 * sineOf (phase * 5.0));
}

double steps (double position, double phase)
{
    const double levels = std::exp2 (4.0 - 3.0 * position);
    return std::round (sineOf (phase) * levels) / levels;
}

double saturatedSub (double position, double phase)
{
    const double drive = std::exp2 (4.0 * position);
    return std::tanh (drive * (sineOf (phase) + 0.15 * position)) / std::tanh (drive);
}

constexpr std::size_t noiseLength = 1 << 17;

/** Random phases under a chosen spectrum, which loops without a seam. */
Table shapedNoise (std::uint64_t seed, const std::function<double (double)>& amplitudeAtHz)
{
    AlignedVector bins (noiseLength), samples (noiseLength);
    Random random (seed);

    for (std::size_t i = 1; i < noiseLength / 2; ++i)
    {
        const double hz = (double) i * FactoryTables::noiseRate / (double) noiseLength;
        const auto bin = std::polar (amplitudeAtHz (hz), pi * random.bipolar());
        bins[2 * i] = (float) bin.real();
        bins[2 * i + 1] = (float) bin.imag();
    }

    Fft (noiseLength).inverse (bins.data(), samples.data());
    double power = 0;

    for (float x : samples)
        power += (double) x * x;

    const auto scale = (float) (0.3 / std::sqrt (power / (double) noiseLength));

    for (float& x : samples)
        x *= scale;

    return Wavetable::fromLoop (samples);
}

/** Sparse clicks of random size, each a short decaying ring. */
Table crackle()
{
    std::vector<float> samples (noiseLength);
    Random random (5);

    for (int click = 0; click < 60; ++click)
    {
        const auto start = random.bits() % noiseLength;
        const float level = std::pow (random.unipolar(), 3.0f) * 0.9f + 0.05f;
        const double hz = 1500.0 + 5000.0 * random.unipolar();

        for (std::size_t i = 0; i < 400; ++i)
        {
            const double seconds = (double) i / FactoryTables::noiseRate;
            samples[(start + i) % noiseLength] += level * (float) (std::exp (-seconds * 2500.0) * sineOf (hz * seconds));
        }
    }

    return Wavetable::fromLoop (samples);
}

/** Random levels held for a while, like the noise channel of an old console. */
Table digitalNoise()
{
    std::vector<float> samples (noiseLength);
    Random random (6);
    float held = 0;

    for (std::size_t i = 0; i < noiseLength; ++i)
    {
        if (i % 16 == 0)
            held = random.bipolar() * 0.5f;

        samples[i] = held;
    }

    return Wavetable::fromLoop (samples);
}
}

FactoryTables::FactoryTables()
{
    tables = {
        fromPartials (4, basicShape),
        fromPartials (32, pulse),
        fromPartials (32, [] (double x, int h) { return scattered (bump (std::log2 ((double) h), 6.0 * x, 0.25) + (h == 1 ? 0.3 : 0.0), h); }),
        fromPartials (32, vowel),
        fromWaveform (32, growl),
        fromWaveform (32, [] (double x, double p) { return sineOf (p + 0.9 * x * sineOf (p * 7.0)); }),
        fromWaveform (32, [] (double x, double p) { return sineOf (p + 1.2 * x * sineOf (p)) + 0.4 * sineOf (2.0 * p + x * sineOf (3.0 * p)); }),
        fromWaveform (32, syncedSaw),
        fromWaveform (32, [] (double x, double p) { return std::sin ((1.0 + 9.0 * x) * std::sin (twoPi * p)); }),
        fromPartials (16, drawbar),
        fromWaveform (16, steps),
        fromPartials (32, phaser),
        fromPartials (32, glass),
        fromPartials (16, strings),
        fromWaveform (16, saturatedSub),
        fromPartials (16, [] (double x, int h) { return scattered (h % 2 == 1 ? std::pow (h, -2.0 + 1.6 * x) : 0.0, h); }),
    };

    noises = {
        shapedNoise (1, [] (double) { return 1.0; }),
        shapedNoise (2, [] (double hz) { return 1.0 / std::sqrt (std::max (hz, 20.0)); }),
        shapedNoise (3, [] (double hz) { return 1.0 / std::max (hz, 30.0); }),
        shapedNoise (4, [] (double hz) { return bump (std::log2 (hz / 2500.0), 0.0, 0.8) + 0.05 * bump (std::log2 (hz / 9000.0), 0.0, 0.6); }),
        crackle(),
        digitalNoise(),
    };
}

const FactoryTables& FactoryTables::shared()
{
    static const FactoryTables instance;
    return instance;
}
}
