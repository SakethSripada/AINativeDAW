#include "DeviceTests.h"
#include "Spectrum.h"
#include "dsp/control/TempoSync.h"
#include "dsp/core/Math.h"
#include "dsp/devices/wavetable/Parameters.h"
#include "dsp/devices/wavetable/WavetableDevice.h"
#include "dsp/synth/Connections.h"
#include "dsp/synth/Wavetable.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <iostream>
#include <string>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
using Type = NoteEvent::Type;

// Positions in the "Basic shapes" table.
constexpr Setting playSine { "osc1.position", 100 };

std::unique_ptr<Processor> synth (std::initializer_list<Setting> settings = {}, double rate = 48000, std::string_view connections = {})
{
    auto device = prepared (WavetableDevice::create, { rate, 512 });
    setText (*device, "connections", connections);

    for (auto& s : settings)
        set (*device, s.id, s.value);

    device->reset();
    return device;
}

Stereo play (Processor& device, std::size_t length, std::span<const NoteEvent> events)
{
    Stereo audio (length);
    run (device, audio, 512, events);
    return audio;
}

NoteEvent on (int offset, int id, float pitch, float velocity = 1)   { return { Type::on, offset, id, pitch, velocity }; }
NoteEvent off (int offset, int id)                                   { return { Type::off, offset, id }; }

/** The pitch of a clean sine over a short stretch. Every sample of a sine is a fixed multiple
    of the sum of its neighbours, and that multiple gives the frequency. */
double pitchOf (const std::vector<float>& x, std::size_t start, std::size_t length, double rate = 48000)
{
    double product = 0, power = 0;

    for (std::size_t i = start + 1; i < start + length; ++i)
    {
        product += (double) x[i] * ((double) x[i - 1] + (double) x[i + 1]);
        power += (double) x[i] * (double) x[i];
    }

    return 69.0 + 12.0 * std::log2 (std::acos (0.5 * product / power) * rate / twoPi / 440.0);
}

double rms (const std::vector<float>& x, std::size_t start, std::size_t end)
{
    double sum = 0;
    for (std::size_t i = start; i < end; ++i)
        sum += (double) (x[i] * x[i]);
    return std::sqrt (sum / (double) (end - start));
}

float largestBend (const std::vector<float>& x, std::size_t start, std::size_t end)
{
    float worst = 0;
    for (std::size_t i = start; i < end; ++i)
        worst = std::max (worst, std::abs (x[i] - 2 * x[i - 1] + x[i - 2]));
    return worst;
}
}

TEST_CASE ("the wavetable synth passes the common checks", "[dsp][wavetable]")
{
    checkCommon (WavetableDevice::create);
}

TEST_CASE ("no wavetable synth parameter clicks when stepped", "[dsp][wavetable]")
{
    checkNoClicks (WavetableDevice::create);
}

TEST_CASE ("a saw is bright, clean and in tune over the keyboard", "[dsp][wavetable]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (int note = 24; note <= 108; note += 7)
        {
            INFO ("note " << note << " at " << rate);
            auto device = synth ({}, rate);
            const auto audio = play (*device, 4096 + 65536, std::array { on (0, 1, (float) note) }).left;
            const double hz = pitchToHz (note);
            const Spectrum spectrum (audio, rate, 4096);
            const double fundamental = spectrum.levelDb (hz);

            CHECK (spectrum.worstSpurDb (hz, 20, 20000) - fundamental < -95.0);

            double worst = 0;
            for (int h = 1; h * hz < 18000; ++h)
                worst = std::max (worst, std::abs (spectrum.levelDb (h * hz) - fundamental + 20.0 * std::log10 (h)));
            CHECK (worst < 0.05);
        }
}

TEST_CASE ("warps and cross-modulation stay clean", "[dsp][wavetable]")
{
    const auto spurDb = [] (std::initializer_list<Setting> settings, int note)
    {
        auto device = synth (settings);
        const auto audio = play (*device, 4096 + 65536, std::array { on (0, 1, (float) note) }).left;
        const double hz = pitchToHz (note);
        const Spectrum spectrum (audio, 48000, 4096);
        double loudest = -200;

        for (int h = 1; h * hz < 20000; ++h)
            loudest = std::max (loudest, spectrum.levelDb (h * hz));

        return spectrum.worstSpurDb (hz, 20, 20000) - loudest;
    };

    for (int warp = 1; warp <= 8; ++warp)
    {
        INFO ("warp " << warp);
        CHECK (spurDb ({ { "osc1.warpMode", (float) warp }, { "osc1.warp", 50 } }, 48) < -95.0);
        CHECK (spurDb ({ { "osc1.warpMode", (float) warp }, { "osc1.warp", 80 } }, 84) < -65.0);
    }

    for (int mode = 1; mode <= 4; ++mode)
    {
        INFO ("modulation " << mode);
        CHECK (spurDb ({ playSine, { "osc2.position", 100 }, { "osc1.modMode", (float) mode }, { "osc1.modAmount", 50 }, { "osc2.octave", 1 } }, 60) < -120.0);
    }
}

TEST_CASE ("pitch is right to a tenth of a cent", "[dsp][wavetable]")
{
    for (float note : { 36.0f, 60.0f, 69.5f, 96.0f, 120.0f })
    {
        auto device = synth ({ playSine });
        CHECK (pitchOf (play (*device, 48000, std::array { on (0, 1, note) }).left, 4800, 43000) == Approx (note).margin (0.001));
    }

    auto device = synth ({ playSine, { "osc1.octave", 1 }, { "osc1.semitones", -5 }, { "osc1.fine", 50 } });
    const std::array events { on (0, 1, 60), NoteEvent { .type = Type::pitchBend, .sampleOffset = 24000, .bendSemitones = -2 } };
    const auto audio = play (*device, 48000, events).left;
    CHECK (pitchOf (audio, 4800, 19000) == Approx (67.5).margin (0.001));
    CHECK (pitchOf (audio, 28800, 19000) == Approx (65.5).margin (0.001));
}

TEST_CASE ("the reported latency is the real one, to the nearest sample", "[dsp][wavetable]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        // The sine starts at phase zero, so its phase later on gives away the delay.
        INFO (rate);
        constexpr std::size_t start = 9600, length = 32768;
        auto device = synth ({ playSine, { "osc1.randomPhase", 0 }, { "osc1.phase", 0 } }, rate);
        const auto audio = play (*device, start + length, std::array { on (0, 1, 60) }).left;
        const double cycle = pitchToHz (60) / rate;
        double sine = 0, cosine = 0;

        for (std::size_t i = 0; i < length; ++i)
        {
            const double x = (double) audio[start + i] * (0.5 - 0.5 * std::cos (twoPi * (double) i / (double) length));
            sine += x * std::sin (twoPi * cycle * (double) (start + i));
            cosine += x * std::cos (twoPi * cycle * (double) (start + i));
        }

        CHECK (-std::atan2 (cosine, sine) / (twoPi * cycle) == Approx (device->latencySamples()).margin (0.51));
    }
}

TEST_CASE ("unison keeps its loudness and spreads evenly", "[dsp][wavetable]")
{
    const auto loudness = [] (int copies)
    {
        auto device = synth ({ { "osc1.unison", (float) copies } });
        const auto audio = play (*device, 48000 * 4, std::array { on (0, 1, 60) });
        return std::pair (20.0 * std::log10 (rms (audio.left, 4800, audio.size())), 20.0 * std::log10 (rms (audio.right, 4800, audio.size())));
    };

    const double single = loudness (1).first;

    for (int copies = 2; copies <= 16; ++copies)
    {
        INFO (copies << " copies");
        const auto [left, right] = loudness (copies);
        CHECK (left == Approx (single).margin (0.5));
        CHECK (right == Approx (single).margin (0.5));
    }
}

TEST_CASE ("a slide bends the sounding note and lands on time", "[dsp][wavetable]")
{
    // Sustain is silent, so a retrigger would show as a jump back to full level.
    for (float seconds : { 0.0137f, 0.1f, 0.25f })
    {
        INFO ("slide of " << seconds << " seconds");
        const std::initializer_list<Setting> settings { playSine, { "env1.sustain", -60 }, { "env1.decay", 3 } };
        constexpr int start = 12345;
        const int end = start + (int) std::lround (seconds * 48000);
        auto device = synth (settings);
        const auto latency = (std::size_t) device->latencySamples();
        const std::array events { on (0, 1, 72), NoteEvent { Type::slide, start, 1, 84, 1, 0, seconds } };
        const auto audio = play (*device, 48000, events).left;

        // The kernel's filter needs a few samples to settle on the new pitch.
        CHECK (std::abs (pitchOf (audio, (std::size_t) end + latency + 8, 96) - 84.0) < 0.01);
        CHECK (std::abs (pitchOf (audio, 36000, 8000) - 84.0) < 0.001);
        CHECK (pitchOf (audio, (std::size_t) (start + end) / 2 + latency - 24, 48) == Approx (78.0).margin (0.15));
        CHECK (pitchOf (audio, (std::size_t) start - 480, 470) == Approx (72.0).margin (0.01));

        // The higher pitch bends sharper by itself; allow what it does at the same level.
        auto steady = synth (settings);
        const auto high = play (*steady, 48000, std::array { on (0, 1, 84) }).left;
        CHECK (largestBend (audio, start - 100, (std::size_t) end + 100) < largestBend (high, 4800, 12000) * 1.01f);

        // The envelope carries on as if nothing had happened.
        const auto plain = synth (settings);
        const auto same = play (*plain, 48000, std::array { on (0, 1, 72) }).left;
        CHECK (20.0 * std::log10 (rms (audio, 36000, 42000) / rms (same, 36000, 42000)) == Approx (0.0).margin (0.05));
    }
}

TEST_CASE ("overlapping notes in legato move the sounding note", "[dsp][wavetable]")
{
    const std::array events { on (0, 1, 72), on (12000, 2, 79), off (24000, 2), off (36000, 1) };

    auto legato = synth ({ playSine, { "mode", 2 }, { "glideTime", 100 }, { "env1.sustain", -60 }, { "env1.decay", 2 } });
    const auto audio = play (*legato, 48000, events).left;
    CHECK (pitchOf (audio, 4800, 4800) == Approx (72.0).margin (0.01));
    CHECK (pitchOf (audio, 14400 - 24, 48) == Approx (75.5).margin (0.2));
    CHECK (pitchOf (audio, 18000, 4800) == Approx (79.0).margin (0.01));
    CHECK (pitchOf (audio, 30000, 4800) == Approx (72.0).margin (0.01));
    CHECK (rms (audio, 16000, 17000) < rms (audio, 11000, 12000));
    CHECK (rms (audio, 40000, 48000) < 1.0e-6);

    auto mono = synth ({ playSine, { "mode", 1 }, { "env1.sustain", -60 }, { "env1.decay", 0.5f } });
    const auto restarted = play (*mono, 48000, events).left;
    CHECK (rms (restarted, 12200, 13200) > 2.0 * rms (restarted, 11000, 12000));
    CHECK (pitchOf (restarted, 12200, 4800) == Approx (79.0).margin (0.01));

    auto lowest = synth ({ playSine, { "mode", 2 }, { "priority", 1 } });
    CHECK (pitchOf (play (*lowest, 24000, events).left, 14400, 4800) == Approx (72.0).margin (0.01));

    auto poly = synth ({ playSine, { "glideTime", 100 }, { "glideMode", 2 } });
    const std::array apart { on (0, 1, 72), off (9600, 1), on (24000, 2, 84) };
    const auto glided = play (*poly, 48000, apart).left;
    CHECK (pitchOf (glided, 26400 - 24, 48) == Approx (78.0).margin (0.2));
    CHECK (pitchOf (glided, 30000, 9600) == Approx (84.0).margin (0.01));
}

TEST_CASE ("replacing every voice at once is silent work", "[dsp][wavetable]")
{
    auto device = synth ({ playSine, { "voices", 64 }, { "osc1.level", -24 }, { "env1.attack", 0.2f } });
    std::vector<NoteEvent> events;

    for (int i = 0; i < 64; ++i)
        events.push_back (on (0, i, 40.0f + (float) i * 0.5f));
    for (int i = 0; i < 64; ++i)
        events.push_back (on (24000, 100 + i, 40.0f + (float) i * 0.5f));

    const auto audio = play (*device, 48000, events).left;
    const float before = largestBend (audio, 12000, 23000);
    CHECK (rms (audio, 20000, 23000) > 0.05);
    CHECK (largestBend (audio, 23990, 25000) < before + 0.001f);
    CHECK (device->meterValue (0) == 64.0f);
}

TEST_CASE ("notes always end", "[dsp][wavetable]")
{
    const auto endsIn = [] (std::span<const NoteEvent> events, std::initializer_list<Setting> settings = {})
    {
        auto device = synth (settings);
        const auto audio = play (*device, 24000, events);
        return rms (audio.left, 20000, 24000);
    };

    CHECK (endsIn (std::array { on (0, 1, 60), off (0, 1) }) == 0.0);
    CHECK (endsIn (std::array { on (0, 1, 60), on (10, 2, 64), NoteEvent { Type::allOff, 4000 } }) == 0.0);
    CHECK (endsIn (std::array { on (0, 1, 60), on (10, 2, 64), off (4000, 1), off (4001, 2) }, { { "mode", 1 } }) == 0.0);
    CHECK (endsIn (std::array { on (0, 1, 60), off (4000, 1) }) == 0.0);
    CHECK (endsIn (std::array { on (0, 1, 60), off (4000, 2) }) > 0.01);
}

TEST_CASE ("moving a parameter leaves no zipper noise", "[dsp][wavetable]")
{
    // A 1 kHz sine has nothing above 8 kHz of its own, so whatever is there comes from the movement.
    const auto noiseAbove8k = [] (std::string_view id, float from, float to, std::initializer_list<Setting> settings, std::string_view connections = {})
    {
        auto device = synth (settings, 48000, connections);
        set (*device, id, from);
        device->reset();
        Stereo audio (48000);
        const std::array events { on (0, 1, 83.21f) };

        for (int block = 0; block * 512 < 48000; ++block)
        {
            const auto start = (std::size_t) block * 512;
            const auto n = std::min<std::size_t> (512, 48000 - start);

            // Forty steps up and down in the second half.
            if (start >= 24000)
                set (*device, id, (block / 2) % 2 == 0 ? to : from);

            Block b { audio.left.data() + start, audio.right.data() + start, (int) n };
            if (block == 0)
                b.events = events;
            device->process (b);
        }

        const Spectrum spectrum ({ audio.left.begin() + 15000, audio.left.end() }, 48000);
        return spectrum.worstSpurDb (1.0e9, 8000, 20000);
    };

    for (auto id : { "osc1.fine", "osc1.pan", "level", "velocity" })
    {
        INFO (id);
        CHECK (noiseAbove8k (id, 0, id == std::string_view ("level") ? -24.0f : 100.0f, { playSine }) < -80.0);
    }

    CHECK (noiseAbove8k ("osc1.level", -60, -6, { playSine }) < -80.0);
    CHECK (noiseAbove8k ("filter1.cutoff", 200, 20000, { playSine, { "filter1.on", 1 } }) < -80.0);
    CHECK (noiseAbove8k ("filter1.resonance", 0, 100, { playSine, { "filter1.on", 1 }, { "filter1.type", 0 }, { "filter1.cutoff", 3000 } }) < -80.0);
    CHECK (noiseAbove8k ("macro1", 0, 100, { playSine }, "Macro 1 > osc1.level -33dB") < -80.0);
    CHECK (noiseAbove8k ("mod1.amount", 0, 100, { playSine, { "macro1", 100 } }, "Macro 1 > osc1.level -33dB") < -80.0);
}

TEST_CASE ("every modulation source and destination does something", "[dsp][wavetable]")
{
    const auto playWith = [] (const std::string& extra, std::initializer_list<Setting> settings = {})
    {
        // The other envelopes and the LFOs have something to be heard through.
        auto device = synth ({ { "osc1.unison", 4 }, { "osc1.warpMode", 1 }, { "osc1.warp", 20 }, { "osc1.modMode", 1 }, { "osc1.modAmount", 20 },
                               { "osc2.on", 1 }, { "osc2.unison", 4 }, { "osc2.warpMode", 2 }, { "osc2.warp", 20 }, { "osc2.modMode", 2 }, { "osc2.modSource", 1 }, { "osc2.modAmount", 20 },
                               { "sub.level", -12 }, { "noise.level", -20 }, { "macro1", 60 }, { "osc1.randomPhase", 0 }, { "osc2.randomPhase", 0 },
                               { "filter1.on", 1 }, { "filter1.type", 8 }, { "filter1.cutoff", 2000 }, { "filter1.morph", 20 }, { "filter1.mix", 60 },
                               { "filter2.on", 1 }, { "filter2.type", 8 }, { "filter2.cutoff", 3000 }, { "filter2.morph", 20 }, { "filter2.mix", 60 },
                               { "env1.attack", 0.02f }, { "env1.decay", 0.05f }, { "env1.sustain", -6 },
                               { "env2.sustain", -6 }, { "env3.sustain", -6 }, { "env4.sustain", -6 } }, 48000,
                             "Env 2 > osc1.position 30%, Env 3 > osc2.position 30%, Env 4 > filter1.cutoff 3oct, LFO 1 > pitch .5st, LFO 2 > pitch .5st, "
                             "LFO 3 > pitch .5st, LFO 4 > pitch .5st, LFO 5 > pitch .5st, LFO 6 > pitch .5st, " + extra);

        for (auto& s : settings)
            set (*device, s.id, s.value);

        device->reset();
        const auto touch = [] (Type type) { return NoteEvent { .type = type, .noteId = 1, .value = 0.8f }; };
        return play (*device, 14400, std::array { on (0, 1, 50, 0.7f), touch (Type::pressure), touch (Type::timbre), touch (Type::wheel), NoteEvent { Type::off, 9600, 1, 50, 0.6f } });
    };

    const auto& table = wavetable::parameterTable();
    const auto plain = playWith ({});

    for (std::size_t i = 1; i < table.destinations.size(); ++i)
    {
        INFO ("destination " << table.destinations[i].id);
        CHECK (differenceDb (plain, playWith ("Macro 1 > " + std::string (table.destinations[i].id) + " " + polysynth::printAmount (table, (int) i, 0.4f))) > -60.0);
    }

    for (std::size_t i = 1; i < table.sourceNames.size(); ++i)
    {
        INFO ("source " << table.sourceNames[i]);
        const auto macro = std::string ("macro") + std::to_string (std::clamp ((int) i - 10, 1, 8));
        CHECK (differenceDb (plain, playWith (std::string (table.sourceNames[i]) + " > pitch 9.6st", { { macro, 60 } })) > -40.0);
    }

    // A second source of zero closes the connection.
    CHECK (differenceDb (plain, playWith ("Macro 1 > pitch 9.6st via Macro 2")) < -100.0);
}

TEST_CASE ("modulation moves its target by what is written", "[dsp][wavetable]")
{
    const auto pitchWith = [] (std::string_view connections, std::initializer_list<Setting> settings)
    {
        auto device = synth (settings, 48000, connections);
        return pitchOf (play (*device, 24000, std::array { on (0, 1, 60) }).left, 4800, 14400);
    };

    CHECK (pitchWith ("Macro 1 > pitch 24st", { playSine, { "macro1", 50 } }) == Approx (72.0).margin (0.001));
    CHECK (pitchWith ("Macro 1 > osc1.fine -30ct", { playSine, { "macro1", 50 } }) == Approx (59.85).margin (0.001));
    CHECK (pitchWith ("Macro 1 > pitch 24st", { playSine, { "macro1", 50 }, { "mod1.amount", 25 } }) == Approx (63.0).margin (0.001));
    CHECK (pitchWith (", Macro 1 > pitch 24st", { playSine, { "macro1", 50 }, { "mod1.amount", 25 } }) == Approx (72.0).margin (0.001));
    CHECK (pitchWith ("Alternate > pitch 2st", { playSine }) == Approx (58.0).margin (0.001));
}

TEST_CASE ("the notes of a synth take turns with Alternate and end as fast as they are let go", "[dsp][wavetable]")
{
    auto device = synth ({ playSine }, 48000, "Alternate > pitch 2st");
    const auto audio = play (*device, 48000, std::array { on (0, 1, 60), off (20000, 1), on (24000, 2, 60) }).left;
    CHECK (pitchOf (audio, 4800, 14400) == Approx (58.0).margin (0.001));
    CHECK (pitchOf (audio, 28800, 14400) == Approx (62.0).margin (0.001));

    const auto tail = [] (float letGo)
    {
        auto released = synth ({ playSine, { "env1.release", 0.5f } }, 48000, "Release velocity > env1.release x.05");
        return rms (play (*released, 24000, std::array { on (0, 1, 60), NoteEvent { Type::off, 9600, 1, 60, letGo } }).left, 14400, 19200);
    };
    CHECK (tail (1) < 0.01 * tail (0));
}

TEST_CASE ("a connection to the rate moves a synced LFO too", "[dsp][wavetable]")
{
    // Two beats for a cycle, twice as fast with the macro up: the square turns after half a beat instead of a whole one.
    const auto turnsAt = [] (float macro)
    {
        auto device = synth ({ playSine, { "lfo1.shape", 4 }, { "lfo1.sync", 1 }, { "lfo1.length", (float) noteLengthIndex ("1/2") }, { "macro1", macro } }, 48000,
                             "LFO 1 > pitch 12st, Macro 1 > lfo1.rate 1oct");
        const auto audio = play (*device, 48000, std::array { on (0, 1, 60) }).left;
        for (std::size_t at = 2400; at < 40000; at += 480) if (pitchOf (audio, at, 480) < 60) return at;
        return std::size_t {};
    };

    CHECK ((double) turnsAt (0) == Approx (24000).margin (600));
    CHECK ((double) turnsAt (100) == Approx (12000).margin (600));
}

TEST_CASE ("changing connections and curves while a note sounds gives no click", "[dsp][wavetable]")
{
    auto device = synth ({ playSine, { "lfo1.shape", 7 }, { "lfo1.rate", 0.5f } }, 48000, "LFO 1 > osc1.level 12dB");
    std::vector<float> all;

    for (int i = 0; i < 12; ++i)
    {
        if (i > 0) setText (*device, "lfo1.curve", i % 2 == 0 ? "0=1" : "0=-1");
        if (i == 5) setText (*device, "connections", "LFO 1 > osc1.pan 100%");
        if (i == 9) setText (*device, "connections", "");
        const auto note = on (0, 1, 60);
        const auto audio = play (*device, 4800, std::span (&note, i == 0 ? 1 : 0)).left;
        all.insert (all.end(), audio.begin(), audio.end());
    }

    // The level falls by 24 dB at once. Without a glide that would be a jump of more than one.
    CHECK (*std::max_element (all.begin(), all.end()) > 1.5f);
    CHECK (largestBend (all, 480, all.size()) < 0.015f);
}

TEST_CASE ("a synced LFO follows the song", "[dsp][wavetable]")
{
    // A square LFO of one beat on the level: loud in the first half of each beat, silent in the second.
    const std::initializer_list<Setting> settings { playSine, { "lfo1.shape", 4 }, { "lfo1.sync", 1 }, { "lfo1.length", (float) noteLengthIndex ("1/4") }, { "lfo1.mode", 1 } };

    // The note starts at a third of a beat, which must not shift the pattern. A beat is 24000 samples.
    auto device = synth (settings, 48000, "LFO 1 > osc1.level 66dB");
    const auto audio = play (*device, 72000, std::array { on (8000, 1, 60) }).left;

    for (std::size_t beat : { 24000, 48000 })
    {
        CHECK (rms (audio, beat + 500, beat + 11500) > 0.1);
        CHECK (rms (audio, beat + 12500, beat + 23500) < 1.0e-5);
    }
}

TEST_CASE ("a table of the user's can be swapped in while playing", "[dsp][wavetable]")
{
    auto device = synth ({ playSine });
    auto& wavetable = dynamic_cast<WavetableDevice&> (*device);
    play (*device, 9600, std::array { on (0, 1, 60) });

    const std::vector<Wavetable::Spectrum> thirdHarmonic { { 0.0, 0.0, 0.0, { 0, -0.5 } } };
    wavetable.setUserTable (0, Wavetable::fromSpectra (thirdHarmonic));
    const auto swapped = play (*device, 24000, {}).left;
    CHECK (pitchOf (swapped, 4800, 14400) == Approx (60.0 + 12.0 * std::log2 (3.0)).margin (0.001));
    CHECK (largestBend (swapped, 2, 2000) < largestBend (swapped, 4800, 9600) * 1.1f);

    wavetable.setUserTable (0, nullptr);
    CHECK (pitchOf (play (*device, 24000, {}).left, 4800, 14400) == Approx (60.0).margin (0.001));
}

TEST_CASE ("cost of the wavetable synth", "[.benchmark]")
{
    const auto percent = [] (std::initializer_list<Setting> settings)
    {
        auto device = synth (settings);
        std::vector<NoteEvent> chord;
        for (int i = 0; i < 16; ++i)
            chord.push_back (on (0, i, 36.0f + 3.0f * (float) i));
        play (*device, 4800, chord);

        double best = 1;
        for (int i = 0; i < 100; ++i)
        {
            const auto start = std::chrono::steady_clock::now();
            play (*device, 2400, {});
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count());
        }
        return best / 0.05 * 100.0;
    };

    std::cout << "16 notes, percent of one core at 48 kHz\n"
              << "  one oscillator             " << percent ({}) << "\n"
              << "  two oscillators of 8       " << percent ({ { "osc2.on", 1 }, { "osc1.unison", 8 }, { "osc2.unison", 8 } }) << "\n"
              << "  with two 24 dB filters     " << percent ({ { "osc2.on", 1 }, { "osc1.unison", 8 }, { "osc2.unison", 8 }, { "filter1.on", 1 }, { "filter2.on", 1 }, { "filter1.cutoff", 900 } }) << "\n"
              << "  one oscillator and ladder  " << percent ({ { "filter1.on", 1 }, { "filter1.type", 9 }, { "filter1.cutoff", 900 }, { "filter1.resonance", 60 } }) << "\n";
}
