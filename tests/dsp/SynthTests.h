#pragma once

#include "DeviceTests.h"
#include "dsp/core/Math.h"
#include "dsp/devices/wavetable/WavetableDevice.h"
#include "dsp/synth/FactorySounds.h"
#include "dsp/synth/FactoryTables.h"

/** Playing the wavetable synth, and measuring what comes out. */
namespace daw::dsp::test
{
using Type = NoteEvent::Type;

// Positions in the "Basic shapes" table.
inline constexpr Setting playSine { "osc1.position", 100 };

inline std::unique_ptr<Processor> synth (std::initializer_list<Setting> settings = {}, double rate = 48000, std::string_view connections = {})
{
    auto device = prepared (WavetableDevice::create, { rate, 512 });
    setText (*device, "connections", connections);

    for (auto& s : settings)
    {
        // Otherwise a table arrives when a worker has built it, which is at another time in every run.
        if (std::string_view (s.id).ends_with (".table")) (void) FactoryTables::shared().table ((int) s.value);
        if (std::string_view (s.id).ends_with (".sound")) (void) FactorySounds::shared().sound ((int) s.value);
        if (s.id == "sample.on") (void) FactorySounds::shared().sound (0);              // the usual ones
        if (s.id == "grain.on") (void) FactorySounds::shared().sound (8);
        set (*device, s.id, s.value);
    }

    device->reset();
    return device;
}

inline Stereo play (Processor& device, std::size_t length, std::span<const NoteEvent> events)
{
    Stereo audio (length);
    run (device, audio, 512, events);
    return audio;
}

inline NoteEvent on (int offset, int id, float pitch, float velocity = 1)   { return { Type::on, offset, id, pitch, velocity }; }
inline NoteEvent off (int offset, int id)                                   { return { Type::off, offset, id }; }

/** The pitch of a clean sine over a short stretch. Every sample of a sine is a fixed multiple
    of the sum of its neighbors, and that multiple gives the frequency. */
inline double pitchOf (const std::vector<float>& x, std::size_t start, std::size_t length, double rate = 48000)
{
    double product = 0, power = 0;

    for (std::size_t i = start + 1; i < start + length; ++i)
    {
        product += (double) x[i] * ((double) x[i - 1] + (double) x[i + 1]);
        power += (double) x[i] * (double) x[i];
    }

    return 69.0 + 12.0 * std::log2 (std::acos (0.5 * product / power) * rate / twoPi / 440.0);
}

inline double rms (const std::vector<float>& x, std::size_t start, std::size_t end)
{
    double sum = 0;
    for (std::size_t i = start; i < end; ++i)
        sum += (double) (x[i] * x[i]);
    return std::sqrt (sum / (double) (end - start));
}

inline float largestBend (const std::vector<float>& x, std::size_t start, std::size_t end)
{
    float worst = 0;
    for (std::size_t i = start; i < end; ++i)
        worst = std::max (worst, std::abs (x[i] - 2 * x[i - 1] + x[i - 2]));
    return worst;
}
}
