#include "dsp/synth/TableSource.h"
#include "dsp/analysis/PitchDetector.h"
#include "dsp/core/Math.h"
#include "dsp/core/Numbers.h"
#include "dsp/core/Random.h"
#include "dsp/spectral/Fft.h"
#include "dsp/synth/Formula.h"
#include <limits>

namespace daw::dsp
{
namespace
{
using Complex = std::complex<double>;
using Spectrum = Wavetable::Spectrum;

constexpr int usualFrames = 32;
constexpr double saturationLevel = 0.57735;             // RMS of a full-scale saw
constexpr double highestPeak = 1.4;

/** Signs, numbers and names of a formula, times the places it is worked out at. This takes about a second. */
constexpr std::size_t mostWork = std::size_t { 1 } << 28;
constexpr std::size_t waveLength = 8192;                // fine enough that what folds back lies under the wave's own harmonics

bool isSilent (const Spectrum& spectrum)
{
    double power = 0;
    for (std::size_t h = 1; h < spectrum.size(); ++h) power += std::norm (spectrum[h]);
    return power < 1.0e-18;
}

double loudestPeak (std::span<const float> audio)
{
    float peak = 0;
    for (const float x : audio) peak = std::max (peak, std::abs (x));
    return peak;
}

/** Cycles cut out of a sound, from where it has begun to where it has faded. */
TableResult cyclesOf (const TableAudio& audio)
{
    constexpr int mostFrames = 64, cyclesPerFrame = 4;
    const auto sample = SampleBuffer::create (audio.samples, {}, audio.sampleRate);
    const auto pitch = detectRootPitch (*sample);
    if (! pitch) return { nullptr, "it has no clear pitch to cut cycles from; use a held note, or a file of 2048-sample cycles" };

    const double period = audio.sampleRate / pitch->hz;
    const double loud = loudestPeak (audio.samples) * 0.05;
    const auto isLoud = [&] (float x) { return std::abs (x) >= loud; };
    const auto start = (double) (std::find_if (audio.samples.begin(), audio.samples.end(), isLoud) - audio.samples.begin());
    const auto end = (double) (audio.samples.rend() - std::find_if (audio.samples.rbegin(), audio.samples.rend(), isLoud));

    // Each frame is measured over a few cycles, with a window that lets no neighbour of a harmonic through.
    const double window = period * cyclesPerFrame, room = end - start - window;
    if (room < 0) return { nullptr, "it is too short; it needs at least a few cycles of a note" };
    const int frames = std::clamp ((int) (room / period) + 1, 1, mostFrames);
    const int top = std::min (Wavetable::maxHarmonics - 1, (int) (0.5 * period));
    std::vector<Spectrum> spectra;

    for (int f = 0; f < frames; ++f)
    {
        const double from = start + (frames > 1 ? room * f / (frames - 1) : 0.0);
        const auto first = (std::size_t) std::ceil (from), last = std::min (audio.samples.size(), (std::size_t) (from + window));
        Spectrum spectrum ((std::size_t) top + 1);

        for (std::size_t i = first; i < last; ++i)
        {
            const double place = ((double) i - from) / period;
            const double weight = (1.0 - std::cos (twoPi * place / cyclesPerFrame)) / window * (double) audio.samples[i];
            const Complex turn = std::polar (1.0, -twoPi * place);
            Complex phase = turn;
            for (int h = 1; h <= top; ++h, phase *= turn) spectrum[(std::size_t) h] += weight * phase;
        }

        // Every fundamental starts at the same phase, so that frames don't cancel as the position moves.
        if (std::abs (spectrum[1]) > 1.0e-9)
        {
            const double turn = -pi / 2 - std::arg (spectrum[1]);
            for (std::size_t h = 1; h < spectrum.size(); ++h) spectrum[h] *= std::polar (1.0, turn * (double) h);
        }

        if (isSilent (spectrum)) continue;
        normalise (spectrum);
        spectra.push_back (std::move (spectrum));
    }

    if (spectra.empty()) return { nullptr, "it is silent" };
    return { Wavetable::fromSpectra (spectra) };
}
}

double usualGain (const Spectrum& spectrum)
{
    constexpr int length = 4096;
    Fft fft (length);
    AlignedVector bins (length), wave (length);
    double power = 0;

    // At a level of one, as the samples of a file can be too large or too small for single precision.
    for (std::size_t h = 1; h < spectrum.size(); ++h) power += 2.0 * std::norm (spectrum[h]);
    const double level = std::max (std::sqrt (power), 1.0e-9);

    for (std::size_t h = 1; h < spectrum.size(); ++h)
    {
        bins[2 * h] = (float) (length * spectrum[h].real() / level);
        bins[2 * h + 1] = (float) (length * spectrum[h].imag() / level);
    }

    fft.inverse (bins.data(), wave.data());
    return std::min (saturationLevel, highestPeak / std::max (1.0e-9, loudestPeak (wave))) / level;
}

void normalise (Spectrum& spectrum)
{
    const double gain = usualGain (spectrum);
    for (auto& c : spectrum) c *= gain;
}

TableResult tableFromFormula (std::string_view text)
{
    const std::string hint = "write partials: 1/h^(1+x) or wave: tanh((1+9*x)*sine(p))";
    const auto colon = text.find (':');
    if (colon == std::string_view::npos) return { nullptr, hint };

    auto head = trimmed (text.substr (0, colon));
    const bool isWave = head.starts_with ("wave");
    if (! isWave && ! head.starts_with ("partials")) return { nullptr, hint };
    head.remove_prefix (isWave ? 4 : 8);
    head = trimmed (head);

    const auto wanted = head.empty() ? std::optional ((double) usualFrames) : readNumber (head);
    if (! wanted || *wanted < 1 || *wanted > Wavetable::maxFrames || *wanted != std::floor (*wanted)) return { nullptr, "a table has 1 to " + std::to_string (Wavetable::maxFrames) + " frames" };
    const int frames = (int) *wanted;

    const auto parsed = Formula::parse (text.substr (colon + 1), isWave ? "xp" : "xh");
    if (! parsed.error.empty()) return { nullptr, parsed.error };

    const auto places = (std::size_t) frames * (isWave ? waveLength : (std::size_t) Wavetable::maxHarmonics);
    if (parsed.formula.length() > mostWork / places)
        return { nullptr, "it is too long for " + std::to_string (frames) + (frames == 1 ? " frame" : " frames") + ", with " + std::to_string (parsed.formula.length()) + " numbers, names and signs; "
                            + std::to_string (mostWork / places) + " are possible, or more with fewer frames" };

    std::vector<Spectrum> spectra;
    std::vector<float> cycle (waveLength);

    for (int f = 0; f < frames; ++f)
    {
        const double x = frames > 1 ? (double) f / (frames - 1) : 0.0;

        if (isWave)
        {
            for (std::size_t i = 0; i < cycle.size(); ++i)
                cycle[i] = (float) std::clamp (parsed.formula.run ({ x, (double) i / (double) cycle.size() }), -1.0e6, 1.0e6);
            spectra.push_back (Wavetable::analyse (cycle));
        }
        else
        {
            // Partials that all start together would pile up into one tall spike, which leaves little room
            // for loudness, so their phases are spread. The fundamental stays put, so that tables line up.
            Spectrum spectrum ((std::size_t) Wavetable::maxHarmonics);
            for (int h = 1; h < Wavetable::maxHarmonics; ++h)
                spectrum[(std::size_t) h] = std::clamp (parsed.formula.run ({ x, (double) h }), -1.0e6, 1.0e6)
                                              * std::polar (0.5, -pi / 2 + (h == 1 ? 0.0 : pi * (double) Random::hash (11, (std::uint64_t) h)));
            spectra.push_back (std::move (spectrum));
        }

        if (isSilent (spectra.back())) return { nullptr, "it is silent at x = " + printNumber (x, 2) };
        normalise (spectra.back());
    }

    return { Wavetable::fromSpectra (spectra) };
}

TableResult tableFromAudio (const TableAudio& audio)
{
    constexpr int usualCycle = 2048;
    const auto length = (int) std::min<std::size_t> (audio.samples.size(), 1 << 28);
    if (loudestPeak (audio.samples) < 1.0e-5) return { nullptr, "it is silent" };

    int cycle = audio.cycleLength;
    if (cycle <= 0 && length >= usualCycle && length % usualCycle == 0 && length / usualCycle <= Wavetable::maxFrames) cycle = usualCycle;
    if (cycle > 0 && (cycle < 16 || cycle > 65536 || cycle > length)) return { nullptr, "its cycles have a length that can't be used" };

    if (cycle <= 0) return cyclesOf (audio);

    // The loudest frame gets the usual loudness, and the others keep their distance from it.
    auto spectra = Wavetable::spectraOf (audio.samples, cycle);
    double gain = std::numeric_limits<double>::max();
    for (auto& s : spectra) if (! isSilent (s)) gain = std::min (gain, usualGain (s));
    if (gain == std::numeric_limits<double>::max()) return { nullptr, "it is silent" };
    for (auto& s : spectra) for (auto& c : s) c *= gain;
    return { Wavetable::fromSpectra (spectra) };
}

std::vector<float> audioFromTable (const Wavetable& table)
{
    std::vector<float> audio;
    audio.reserve ((std::size_t) (table.numFrames() * exportedCycle));
    for (int f = 0; f < table.numFrames(); ++f)
        for (int i = 0; i < exportedCycle; ++i) audio.push_back (table.read (0, f, (double) i / exportedCycle));
    return audio;
}
}
