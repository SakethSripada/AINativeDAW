#include "dsp/synth/Wavetable.h"
#include "dsp/core/Kaiser.h"
#include "dsp/spectral/Fft.h"
#include <bit>

namespace daw::dsp
{
namespace
{
using Complex = std::complex<double>;

// Neighbours past either end of a frame, so a read never has to wrap.
constexpr int guardBefore = 1, guardAfter = 4;

/** How much cubic B-spline interpolation attenuates a harmonic, relative to unit samples. */
double splineResponse (double harmonic, double length)
{
    const double linear = sinc (harmonic / length);
    return linear * linear * linear * linear;
}
}

Wavetable::Level Wavetable::makeLevel (int length, int frames)
{
    Wavetable::Level level;
    level.lengthLog2 = std::countr_zero ((unsigned) length);
    level.frameStride = length + guardBefore + guardAfter;
    level.data.resize ((std::size_t) level.frameStride * (std::size_t) frames);
    return level;
}

/** The kernel leaves out the spline's factor of 1/6, so it goes in here. */
void Wavetable::storeFrame (Level& level, int frame, std::span<const float> wave)
{
    const int length = 1 << level.lengthLog2;
    float* out = level.data.data() + (std::size_t) frame * (std::size_t) level.frameStride;

    for (int i = 0; i < level.frameStride; ++i)
        out[i] = wave[(std::size_t) ((i - guardBefore + length) & (length - 1))] * (1.0f / 6.0f);
}

std::shared_ptr<const Wavetable> Wavetable::fromSpectra (std::span<const Spectrum> spectra)
{
    auto table = std::make_shared<Wavetable>();
    table->frames = std::clamp ((int) spectra.size(), 1, maxFrames);
    table->levels.reserve ((std::size_t) numLevels);

    for (int l = 0; l < numLevels; ++l)
    {
        const int top = std::min (maxHarmonics >> l, maxHarmonics - 1);
        const int length = std::max (256, 8 * (maxHarmonics >> l));
        auto level = makeLevel (length, table->frames);
        Fft fft (length);
        AlignedVector bins ((std::size_t) length), wave ((std::size_t) length);

        for (std::size_t frame = 0; frame < std::min (spectra.size(), (std::size_t) table->frames); ++frame)
        {
            const auto& spectrum = spectra[frame];
            std::fill (bins.begin(), bins.end(), 0.0f);

            for (int h = 1; h <= std::min (top, (int) spectrum.size() - 1); ++h)
            {
                const Complex c = spectrum[(std::size_t) h] * ((double) length / splineResponse (h, length));
                bins[(std::size_t) (2 * h)] = (float) c.real();
                bins[(std::size_t) (2 * h + 1)] = (float) c.imag();
            }

            fft.inverse (bins.data(), wave.data());
            storeFrame (level, (int) frame, wave);
        }

        table->levels.push_back (std::move (level));
    }

    return table;
}

std::shared_ptr<const Wavetable> Wavetable::fromCycles (std::span<const float> audio, int samplesPerCycle, bool alignPhase)
{
    std::vector<Spectrum> spectra;
    const auto cycle = (std::size_t) std::max (samplesPerCycle, 2);

    for (std::size_t start = 0; start + cycle <= audio.size() && spectra.size() < (std::size_t) maxFrames; start += cycle)
    {
        auto spectrum = analyse (audio.subspan (start, cycle));

        if (alignPhase && std::abs (spectrum[1]) > 1.0e-9)
        {
            const double turn = -pi / 2 - std::arg (spectrum[1]);

            for (std::size_t h = 1; h < spectrum.size(); ++h)
                spectrum[h] *= std::polar (1.0, turn * (double) h);
        }

        spectra.push_back (std::move (spectrum));
    }

    return fromSpectra (spectra);
}

std::shared_ptr<const Wavetable> Wavetable::fromLoop (std::span<const float> audio)
{
    const auto length = audio.size();
    AlignedVector wave (audio.begin(), audio.end()), bins (length);
    Fft fft ((int) length);
    fft.forward (wave.data(), bins.data());

    // Dividing by the spline sampled at whole positions makes it pass through every sample,
    // so a loop played at its own rate comes back unchanged.
    const auto correction = [&] (std::size_t bin) { return (float) (3.0 / (2.0 + std::cos (twoPi * (double) bin / (double) length))); };
    bins[1] *= correction (length / 2);

    for (std::size_t i = 1; i < length / 2; ++i)
    {
        bins[2 * i] *= correction (i);
        bins[2 * i + 1] *= correction (i);
    }

    fft.inverse (bins.data(), wave.data());
    auto table = std::make_shared<Wavetable>();
    table->frames = 1;
    table->levels.push_back (makeLevel ((int) length, 1));
    storeFrame (table->levels.front(), 0, wave);
    return table;
}

Wavetable::Spectrum Wavetable::analyse (std::span<const float> cycle)
{
    const auto length = cycle.size();
    const auto top = std::min ((std::size_t) maxHarmonics - 1, (length - 1) / 2);
    Spectrum result (top + 1);

    if (std::has_single_bit (length) && length >= 32)
    {
        AlignedVector wave (cycle.begin(), cycle.end()), bins (length);
        Fft ((int) length).forward (wave.data(), bins.data());

        for (std::size_t h = 1; h <= top; ++h)
            result[h] = Complex (bins[2 * h], bins[2 * h + 1]) / (double) length;

        return result;
    }

    std::vector<Complex> roots (length);
    for (std::size_t i = 0; i < length; ++i)
        roots[i] = std::polar (1.0 / (double) length, -twoPi * (double) i / (double) length);

    for (std::size_t h = 1; h <= top; ++h)
        for (std::size_t i = 0, angle = 0; i < length; ++i, angle = (angle + h) % length)
            result[h] += (double) cycle[i] * roots[angle];

    return result;
}

TableView Wavetable::level (int index) const
{
    const auto& chosen = levels[std::min ((std::size_t) index, levels.size() - 1)];
    return { chosen.data.data(), chosen.frameStride, frames, chosen.lengthLog2 };
}

int Wavetable::levelFor (double cycleHz, double limitHz)
{
    int level = 0;

    while (level < numLevels - 1 && cycleHz * (maxHarmonics >> level) > limitHz)
        ++level;

    return level;
}

float Wavetable::read (int levelIndex, int frame, double phase) const
{
    const auto source = level (levelIndex);
    const double position = (phase - std::floor (phase)) * (double) (1 << source.lengthLog2);
    const int index = (int) position;
    const double t = position - index, u = 1.0 - t;
    const float* x = source.data + (std::ptrdiff_t) frame * source.frameStride + index;
    return (float) (u * u * u * x[0] + (4.0 + t * t * (3.0 * t - 6.0)) * x[1]
                    + (4.0 + u * u * (3.0 * u - 6.0)) * x[2] + t * t * t * x[3]);
}
}
