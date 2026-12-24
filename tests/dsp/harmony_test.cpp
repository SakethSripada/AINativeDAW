#include "EffectMeasurements.h"
#include "SungMeasurements.h"
#include "dsp/devices/harmony/HarmonyDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <iostream>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
constexpr double rate = 48000;
const Factory create = [] { return std::make_unique<HarmonyDevice>(); };

/** One voice in the middle, without the lead and as exact as it can be. */
const std::vector<Preset> alone { { "lead", -60 }, { "loosen", 0 }, { "retune", 0 }, { "voice1.level", 0 }, { "voice1.pan", 0 }, { "voice1.delay", 0 }, { "voice2.on", 0 } };

Sung sungAt (double pitch, double vibrato = 20, bool startsWithS = false)
{
    const SungNote note { .start = 0.2, .length = 1.2, .pitch = pitch, .vibratoCents = vibrato, .startsWithS = startsWithS };
    return Singer {}.sing (std::span (&note, 1), 1.5);
}

double pitchOfVoice (double sung, std::vector<Setting> settings, Transport song = {}, std::vector<NoteEvent> notes = {})
{
    auto device = prepared (withDefaults (create, alone));
    for (auto& s : settings) set (*device, s.id, s.value);
    auto audio = sungAt (sung).audio;

    for (std::size_t at = 0; at < audio.size(); at += 480)
    {
        Block block { audio.left.data() + at, audio.right.data() + at, (int) std::min<std::size_t> (480, audio.size() - at) };
        block.transport = song;
        if (at == 0) block.events = notes;
        device->process (block);
    }

    const auto found = pitchesOf (audio.left, rate, 0.6, 1.3);
    CHECK (rangeOf (found) < 0.15);
    return meanOf (found);
}
}

TEST_CASE ("harmony passes the common checks", "[dsp][harmony]")
{
    checkCommon (create);
    checkCommon (withDefaults (create, { { "voice3.on", 1 }, { "voice4.on", 1 }, { "voice1.formant", -7 }, { "voice2.formant", 6 }, { "loosen", 100 } }));
}

TEST_CASE ("no setting of harmony clicks", "[dsp][harmony]")
{
    // These move the pitch, the vowel or the time by design.
    const std::string_view excluded[] { "voice1.interval", "voice2.interval", "voice3.interval", "voice4.interval", "mode", "scale", "root", "follow",
                                        "voice1.formant", "voice2.formant", "voice3.formant", "voice4.formant", "voice1.delay", "voice2.delay", "voice3.delay", "voice4.delay" };
    checkNoClicks (create, excluded);
}

TEST_CASE ("harmonies are notes of the key, counted from the note that is meant", "[dsp][harmony]")
{
    Transport inC;
    inC.keyNotes = findScale ("major")->notes;
    const auto near = [] (double pitch) { return Approx (pitch).margin (0.04); };

    // A third above C is E, and above D it is F.
    CHECK (pitchOfVoice (60.3, {}, inC) == near (64));
    CHECK (pitchOfVoice (61.8, {}, inC) == near (65));
    CHECK (pitchOfVoice (57.2, { { "voice1.interval", -3 } }, inC) == near (52));
    CHECK (pitchOfVoice (60.3, { { "follow", 0 }, { "root", 9 }, { "scale", 0 } }, inC) == near (64));      // A major: C# and E
    CHECK (pitchOfVoice (60.3, { { "mode", 1 }, { "voice1.interval", 3 } }, inC) == near (63));
    CHECK (pitchOfVoice (60.3, { { "mode", 1 }, { "voice1.interval", -12 }, { "voice1.detune", 30 } }) == near (48.3));

    const NoteEvent key { .noteId = 4, .pitch = 66 };
    CHECK (pitchOfVoice (60.3, { { "mode", 2 } }, inC, { key }) == near (66));
}

TEST_CASE ("with played notes the voices sing only while keys are down", "[dsp][harmony]")
{
    auto device = prepared (withDefaults (create, alone));
    set (*device, "mode", 2);
    const auto sung = sungAt (57);
    const NoteEvent notes[] { { .sampleOffset = 24000, .noteId = 1, .pitch = 64 }, { .type = NoteEvent::Type::off, .sampleOffset = 43200, .noteId = 1 } };
    const auto out = inTime (*device, sung.audio, notes);
    const auto part = [&] (double from, double to) { return 10.0 * std::log10 (powerOf (std::span (out.left).subspan ((std::size_t) (from * rate), (std::size_t) ((to - from) * rate))) / ((to - from) * rate)); };
    CHECK (part (0.25, 0.45) < -90);
    CHECK (part (0.60, 0.85) > -20);
    CHECK (part (1.00, 1.30) < -90);
}

TEST_CASE ("consonants of harmony voices are as loud as they are set", "[dsp][harmony]")
{
    const auto sung = sungAt (57, 20, true);
    const auto hiss = [&] (float percent)
    {
        auto device = prepared (withDefaults (create, alone));
        set (*device, "consonants", percent);
        device->reset();
        const auto out = inTime (*device, sung.audio);
        const auto part = [&] (const Stereo& s) { return powerOf (std::span (s.left).subspan ((std::size_t) (0.12 * rate), (std::size_t) (0.05 * rate))); };
        return 10.0 * std::log10 (part (out) / part (sung.audio));
    };

    CHECK (hiss (0) < -60);
    CHECK (hiss (50) - hiss (100) == Approx (-6.02).margin (0.05));
    CHECK (hiss (100) == Approx (-3.01).margin (0.1));          // the pan law in the middle
}

TEST_CASE ("loosened voices differ from each other, and the lead stays as it is", "[dsp][harmony]")
{
    const auto sung = sungAt (57);
    auto silent = prepared (withDefaults (create, { { "voice1.on", 0 }, { "voice2.on", 0 } }));
    CHECK (differenceDb (sung.audio, inTime (*silent, sung.audio)) < -120);

    // Two voices on one note would otherwise only be louder.
    const auto sum = [&] (float loosen)
    {
        auto device = prepared (withDefaults (create, { { "lead", -60 }, { "loosen", loosen }, { "voice1.interval", 0 }, { "voice2.interval", 0 },
                                                        { "voice1.pan", -100 }, { "voice2.pan", 100 }, { "voice1.level", 0 }, { "voice2.level", 0 }, { "voice1.delay", 10 }, { "voice2.delay", 10 } }));
        const auto out = inTime (*device, sung.audio);
        double both = 0, all = 0;
        for (std::size_t n = 30000; n < 60000; ++n) { both += (double) out.left[n] * out.right[n]; all += 0.5 * ((double) out.left[n] * out.left[n] + (double) out.right[n] * out.right[n]); }
        return both / all;
    };
    CHECK (sum (0) > 0.99);
    CHECK (sum (100) < 0.9);
}

TEST_CASE ("harmony does nothing ugly to chords and noise", "[dsp][harmony]")
{
    const SungNote chord[] { { .start = 0.05, .length = 1.8, .pitch = 48.2 }, { .start = 0.05, .length = 1.8, .pitch = 52.1, .vowel = vowelEe }, { .start = 0.05, .length = 1.8, .pitch = 55.3, .vowel = vowelOo } };
    for (const auto& input : { Singer {}.sing (chord, 2.0).audio, noise (0.25f, 96000) })
    {
        auto device = prepared (create);
        const auto out = inTime (*device, input);
        CHECK (levelChange (input.left, out.left) < 4.0);
        CHECK (roughness (out.left) < 2.0 * roughness (input.left));
    }
}

TEST_CASE ("four harmony voices cost little", "[dsp][harmony]")
{
    auto device = prepared (withDefaults (create, { { "voice3.on", 1 }, { "voice4.on", 1 } }));
    const double cost = cpuPercentOf (*device, sungAt (57).audio, rate);
    std::cout << "harmony: delay " << 1000.0 * device->latencySamples() / rate << " ms, four voices cost " << cost << " %\n";
    CHECK (cost < 8.0);
}

TEST_CASE ("harmony follows keys that overlap, and bends", "[dsp][harmony]")
{
    using Type = NoteEvent::Type;
    const SungNote long1 { .start = 0.1, .length = 2.7, .pitch = 57 };
    const auto sung = Singer {}.sing (std::span (&long1, 1), 3.0);
    const auto levelIn = [&] (const Stereo& out, double from, double to) { return 10.0 * std::log10 (powerOf (std::span (out.left).subspan ((std::size_t) (from * rate), (std::size_t) ((to - from) * rate))) / ((to - from) * rate)); };

    // The new chord goes down 10 ms before the old one is let go.
    const NoteEvent chords[] { { .noteId = 1, .pitch = 60 }, { .noteId = 2, .pitch = 64 }, { .sampleOffset = 48000, .noteId = 3, .pitch = 62 }, { .sampleOffset = 48000, .noteId = 4, .pitch = 65 },
                               { .type = Type::off, .sampleOffset = 48480, .noteId = 1 }, { .type = Type::off, .sampleOffset = 48480, .noteId = 2 } };
    auto two = prepared (withDefaults (create, { { "mode", 2 }, { "lead", -60 } }));
    const auto out = inTime (*two, sung.audio, chords);
    CHECK (levelIn (out, 1.4, 2.4) == Approx (levelIn (out, 0.4, 0.9)).margin (2));

    const auto after = [&] (std::vector<NoteEvent> notes)
    {
        auto one = prepared (withDefaults (create, alone));
        set (*one, "mode", 2);
        return meanOf (pitchesOf (inTime (*one, sung.audio, notes).left, rate, 2.0, 2.7));
    };

    const NoteEvent first { .noteId = 1, .pitch = 60 }, second { .sampleOffset = 24000, .noteId = 2, .pitch = 64 };
    CHECK (after ({ first, second }) == Approx (64).margin (0.04));
    CHECK (after ({ first, second, { .type = Type::off, .sampleOffset = 60000, .noteId = 2 } }) == Approx (60).margin (0.04));      // the first is still down
    CHECK (after ({ first, { .type = Type::pitchBend, .sampleOffset = 24000, .bendSemitones = 2 } }) == Approx (62).margin (0.04));
    CHECK (after ({ first, { .type = Type::noteBend, .sampleOffset = 24000, .noteId = 1, .bendSemitones = -1 } }) == Approx (59).margin (0.04));
}

TEST_CASE ("a harmony voice is as loud as the singer at every interval", "[dsp][harmony]")
{
    for (auto vowel : { vowelAh, vowelEe, vowelOo })
        for (double pitch : { 45.0, 60.0, 64.0, 72.0, 76.0 })
            for (float interval : { -12.0f, 4.0f, 7.0f, 12.0f })
            {
                const SungNote note { .start = 0.05, .length = 0.9, .pitch = pitch, .vibratoCents = 30, .vowel = vowel };
                const auto sung = Singer {}.sing (std::span (&note, 1), 1.0);
                auto device = prepared (withDefaults (create, alone));
                set (*device, "mode", 1);
                set (*device, "voice1.interval", interval);
                INFO ("F1 " << vowel.formants[0] << ", sung " << pitch << ", interval " << interval);
                CHECK (levelChange (sung.audio.left, inTime (*device, sung.audio).left) == Approx (-3.01).margin (1.0));        // the pan law in the middle
            }
}
