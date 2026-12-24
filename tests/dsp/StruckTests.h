#pragma once

#include "Spectrum.h"
#include "SynthTests.h"

/** Playing the modeled instruments, and measuring what they do. */
namespace daw::dsp::test
{
/** With settings that aren't the defaults, given by their ids. */
inline std::unique_ptr<Processor> modeled (const Factory& make, std::initializer_list<Setting> settings, double rate = 48000)
{
    auto device = prepared (make, { rate, 512 });
    for (auto& s : settings) set (*device, s.id, s.value);
    device->reset();
    return device;
}

inline double decibels (double amplitude)       { return 20.0 * std::log10 (std::max (1.0e-10, amplitude)); }

/** The level in dB between two times in seconds. */
inline double levelBetween (const std::vector<float>& audio, double from, double to, double rate = 48000)
{
    return decibels (rms (audio, (std::size_t) (from * rate), (std::size_t) (to * rate)));
}

/** The partial nearest to a frequency that is loudest within some cents of it, from audio that starts at a time. */
inline double partialHz (const std::vector<float>& audio, double nearHz, double cents, double from = 0.1, double rate = 48000)
{
    constexpr std::size_t length = 1 << 16;
    const auto start = (std::size_t) (from * rate);
    std::vector<float> part (length);
    std::copy_n (audio.begin() + (std::ptrdiff_t) start, std::min (length, audio.size() - start), part.begin());
    const auto levels = windowedSpectrum (part, 10);
    const double binHz = rate / (double) length;
    auto best = (std::size_t) std::max (1.0, nearHz * std::exp2 (-cents / 1200) / binHz);
    for (auto i = best; i < std::min (levels.size() - 1, (std::size_t) (nearHz * std::exp2 (cents / 1200) / binHz) + 2); ++i)
        if (levels[i] > levels[best]) best = i;

    // The top of a parabola through the logarithms of three bins.
    const double a = std::log (levels[best - 1] + 1.0e-20), b = std::log (levels[best] + 1.0e-20), c = std::log (levels[best + 1] + 1.0e-20);
    return ((double) best + 0.5 * (a - c) / (a - 2 * b + c)) * binHz;
}

inline double centsBetween (double hz, double reference)      { return 1200.0 * std::log2 (hz / reference); }

/** The largest jump of the second difference where one thing ends and another begins, beside what it is elsewhere. */
inline double clickAt (const std::vector<float>& audio, std::size_t place, std::size_t around = 2400)
{
    const float usual = std::max (largestBend (audio, place - around, place - 64), largestBend (audio, place + 512, place + around));
    return (double) largestBend (audio, place - 64, place + 512) / std::max (1.0e-6, (double) usual);
}

/** A device that plays a key while a setting jumps in the middle, for clickAt. */
inline std::vector<float> withStep (Processor& device, std::string_view id, float value, float key = 48)
{
    auto audio = play (device, 24064, std::array { on (0, 1, key) }).left;
    set (device, id, value);
    const auto after = play (device, 24064, {}).left;
    audio.insert (audio.end(), after.begin(), after.end());
    return audio;
}

/** How far a held note's pitch swings, in cents, where the pressure on the channel came before the key. */
inline double swingFromPressure (Processor& device, float pressure = 1)
{
    NoteEvent touch;
    touch.type = Type::channelPressure;
    touch.value = pressure;
    const auto audio = play (device, 48000, std::array { touch, on (64, 1, 69, 0.1f) }).left;
    double low = 1000, high = 0;
    for (std::size_t at = 9600; at < 40000; at += 480)
    {
        const double pitch = pitchOf (audio, at, 960);
        low = std::min (low, pitch);
        high = std::max (high, pitch);
    }
    return 100 * (high - low);
}
}
