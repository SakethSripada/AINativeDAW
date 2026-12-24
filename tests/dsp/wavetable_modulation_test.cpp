#include "SynthTests.h"
#include "Spectrum.h"
#include "dsp/control/TempoSync.h"
#include "dsp/devices/wavetable/Parameters.h"
#include "dsp/synth/Connections.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <string>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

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
                               { "env2.sustain", -6 }, { "env3.sustain", -6 }, { "env4.sustain", -6 },
                               { "osc3.on", 1 }, { "osc3.unison", 4 }, { "osc3.warpMode", 3 }, { "osc3.warp", 20 }, { "osc3.modMode", 1 }, { "osc3.modAmount", 20 }, { "osc3.randomPhase", 0 },
                               { "sample.on", 1 }, { "sample.sound", 9 }, { "sample.start", 10 }, { "grain.on", 1 }, { "grain.density", 60 } }, 48000,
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

TEST_CASE ("the tail counts what lengthens the release", "[dsp][wavetable]")
{
    struct Case { const char* connections; float macro, seconds; };
    for (auto& c : { Case { "", 100, 1 }, Case { "Macro 1 > env1.release x4", 100, 4 }, Case { "Macro 1 > env1.release x4", 0, 1 }, Case { "Macro 1 > env1.release x4", 50, 2 },
                     Case { "Velocity > env1.release x4", 0, 4 }, Case { "LFO 1 > env1.release x.25", 0, 4 }, Case { "Velocity > env1.release x.25", 0, 1 }, Case { "Velocity > env1.release x4 via Macro 1", 50, 2 } })
    {
        INFO (c.connections << " at " << c.macro);
        auto device = synth ({ playSine, { "env1.release", 1 }, { "macro1", c.macro } }, 48000, c.connections);
        CHECK (device->tailSeconds() == Approx (c.seconds).epsilon (0.01));

        // By then the note has gone.
        const auto end = (std::size_t) (9600 + device->tailSeconds() * 48000);
        const auto audio = play (*device, end + 4800, std::array { on (0, 1, 60), off (9600, 1) }).left;
        CHECK (rms (audio, end, end + 4800) < 0.001 * rms (audio, 4800, 9600));
    }
}

TEST_CASE ("frequency modulation doesn't depend on the block size while the pitch moves", "[dsp][wavetable]")
{
    const auto playIn = [] (int blockSize)
    {
        auto device = synth ({ playSine, { "osc2.position", 100 }, { "osc1.modMode", 2 }, { "osc1.modAmount", 50 }, { "osc1.randomPhase", 0 }, { "osc2.randomPhase", 0 } });
        Stereo audio (24000);
        const NoteEvent events[] { on (0, 1, 48), { .type = Type::pitchBend, .sampleOffset = 4801, .bendSemitones = 2 }, { .type = Type::slide, .sampleOffset = 12000, .noteId = 1, .pitch = 55, .slideSeconds = 0.05f } };
        run (*device, audio, blockSize, events);
        return audio;
    };

    const auto usual = playIn (480);
    for (int blockSize : { 1, 37 })
    {
        INFO (blockSize);
        CHECK (differenceDb (usual, playIn (blockSize)) < -80.0);
    }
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
        CHECK (largestBend (audio, beat + 12500, beat + 23500) < 1.0e-5f);
    }
}
