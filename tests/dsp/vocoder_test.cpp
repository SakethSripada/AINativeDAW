#include "EffectMeasurements.h"
#include "SungMeasurements.h"
#include "dsp/core/MusicalScale.h"
#include "dsp/devices/vocoder/VocoderDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <iostream>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
constexpr double rate = 48000;
const Factory create = [] { return std::make_unique<VocoderDevice>(); };
const Factory createMouth = withDefaults (create, { { "engine", 1 } });

/** Only the vocoder's own sound, exact and in the middle. */
const std::vector<Preset> plain { { "consonants", 0 }, { "noise", 0 }, { "detune", 0 }, { "idle", 0 } };

Sung sungAt (double pitch, Vowel vowel = vowelAh)
{
    const SungNote note { .start = 0.1, .length = 1.3, .pitch = pitch, .vowel = vowel };
    return Singer {}.sing (std::span (&note, 1), 1.5);
}

/** The mean level in dB of a sound in each band. */
std::vector<double> bandLevels (const std::vector<float>& audio, const BandBank::Design& design)
{
    BandBank bank;
    bank.reset();
    std::array<Float4, BandBank::maxGroups> sums;
    sums.fill (0.0f);

    for (std::size_t n = 0; n < audio.size(); ++n)
        for (int g = 0; g < design.numGroups(); ++g)
        {
            const auto y = bank.process (audio[n], design, g);
            if (n > audio.size() / 5) sums[(std::size_t) g] += y * y;
        }

    std::vector<double> levels;
    for (int band = 0; band < design.numBands; ++band)
    {
        float lanes[4];
        sums[(std::size_t) band / 4].store (lanes);
        levels.push_back (10.0 * std::log10 ((double) lanes[band % 4]));
    }
    return levels;
}
}

TEST_CASE ("vocoder passes the common checks", "[dsp][vocoder]")
{
    checkCommon (create);
    checkCommon (createMouth);
}

TEST_CASE ("no setting of vocoder clicks", "[dsp][vocoder]")
{
    // These choose other notes or another sound.
    const std::string_view excluded[] { "octave", "idle", "wave", "noise", "shift", "low", "high", "attack" };
    checkNoClicks (create, excluded);
    checkNoClicks (createMouth, excluded);
}

TEST_CASE ("a tone moves only the bands next to it", "[dsp][vocoder]")
{
    for (const int count : { 8, 12, 20, 40 })
    {
        BandVocoder bands;
        BandVocoder::Settings settings;
        settings.bands = count;
        settings.releaseSeconds = 0.02;
        bands.prepare (rate);

        for (const int band : { 2, count / 2, count - 3 })
        {
            bands.reset (settings);
            const double hertz = settings.lowHz * std::pow (settings.highHz / settings.lowHz, (double) band / (count - 1));

            for (int n = 0; n < 24000; n += 16)
            {
                float voice[16], left[16] {}, right[16] {};
                for (int i = 0; i < 16; ++i) voice[i] = 0.25f * (float) std::sin (twoPi * hertz * (n + i) / rate) * std::min (1.0f, (float) (n + i) / 4800.0f);
                bands.process (voice, left, right, settings, 0, 16);
            }

            const auto relative = [&] (int other) { return 20.0 * std::log10 (bands.level (other) / bands.level (band)); };
            INFO (count << " bands, band " << band);
            CHECK (relative (band - 2) < -35);
            CHECK (relative (band + 2) < -35);
            CHECK (relative (band + 1) > -26);
        }
    }
}

TEST_CASE ("noise takes on the levels of the voice in every band", "[dsp][vocoder]")
{
    // A steady sound with a level that is different everywhere.
    auto voice = noise (0.2f, 4 * 48000);
    Svf bump, slope;
    const auto one = Svf::Coefficients::bandPass (700, 1.5, rate), two = Svf::Coefficients::bandPass (2600, 2, rate);
    for (std::size_t n = 0; n < voice.size(); ++n)
        voice.left[n] = voice.right[n] = (float) (bump.process (voice.left[n], one) + 0.4 * slope.process (voice.left[n], two) + 0.02 * voice.left[n]);

    Random random (77);
    Stereo carrier (voice.size());
    for (std::size_t n = 0; n < carrier.size(); ++n) carrier.left[n] = carrier.right[n] = 0.2f * random.bipolar();

    auto device = prepared (withDefaults (create, plain));
    set (*device, "source", 1);
    set (*device, "whiten", 100);
    set (*device, "bands", 20);
    set (*device, "attack", 20);
    set (*device, "release", 20);
    const auto out = inTime (*device, voice, {}, &carrier);

    BandBank::Design design;
    design.set (20, 90, 9000, rate);
    const auto wanted = bandLevels (voice.left, design), found = bandLevels (out.left, design);
    double mean = 0, worst = 0;
    for (std::size_t b = 0; b < 20; ++b) mean += (found[b] - wanted[b]) / 20;
    for (std::size_t b = 0; b < 20; ++b) worst = std::max (worst, std::abs (found[b] - wanted[b] - mean));
    std::cout << "noise as a voice: level " << mean << " dB, worst band " << worst << " dB off\n";
    CHECK (std::abs (mean) < 6);
    CHECK (worst < 1.5);
}

TEST_CASE ("vowels stay the same when a synth sings them", "[dsp][vocoder]")
{
    for (auto& engine : { withDefaults (create, { { "bands", 40 }, { "whiten", 100 } }), createMouth })
        for (auto& vowel : { vowelAh, vowelEe, vowelOo })
        {
            auto device = prepared (withDefaults (engine, plain));
            const NoteEvent key { .noteId = 1, .pitch = 43, .velocity = 1 };
            const auto input = sungAt (50, vowel);
            const auto out = inTime (*device, input.audio, std::span (&key, 1));
            const auto same = sungAt (43, vowel);
            const double factor = vowelShift (out.left, same.audio.left, pitchToHz (43.0), rate);
            std::cout << "vocoder: vowel x" << factor << ", level " << levelChange (input.audio.left, out.left) << " dB\n";
            CHECK (std::abs (factor - 1.0) < 0.05);
            CHECK (levelChange (input.audio.left, out.left) < 5.0);
        }
}

TEST_CASE ("the mouth sounds the same at every sample rate", "[dsp][vocoder]")
{
    const auto levels = [] (double sampleRate, Vowel vowel)
    {
        const SungNote note { .start = 0.1, .length = 0.9, .pitch = 45, .vowel = vowel };
        const auto sung = Singer { .sampleRate = sampleRate }.sing (std::span (&note, 1), 1.1);
        const NoteEvent key { .noteId = 1, .pitch = 33 };
        auto device = prepared (withDefaults (create, { { "engine", 1 }, { "detune", 0 }, { "noise", 0 }, { "consonants", 0 } }), { sampleRate, 512 });
        const auto out = inTime (*device, sung.audio, std::span (&key, 1));
        const std::vector<float> middle (out.left.begin() + (long) (0.4 * sampleRate), out.left.begin() + (long) (0.9 * sampleRate));
        std::vector<double> found;

        for (double hertz : { 300.0, 700.0, 1220.0, 2300.0, 3600.0 })
        {
            double energy = 1.0e-12;
            for (int h = (int) (hertz * 0.88 / 55.0); h <= (int) (hertz * 1.12 / 55.0); ++h) energy += std::pow (10.0, levelAt (middle, h * 55.0, sampleRate) / 10.0);
            found.push_back (10.0 * std::log10 (energy));
        }

        return found;
    };

    for (auto vowel : { vowelAh, vowelOo })
    {
        const auto usual = levels (48000, vowel);
        for (double sampleRate : { 44100.0, 96000.0, 176400.0, 192000.0 })
        {
            const auto other = levels (sampleRate, vowel);
            for (std::size_t i = 0; i < usual.size(); ++i)
            {
                INFO ("F1 " << vowel.formants[0] << " at " << sampleRate << ", band " << i);
                CHECK (other[i] == Approx (usual[i]).margin (3.5));
            }
        }
    }
}

TEST_CASE ("the mouth can be made bigger and smaller", "[dsp][vocoder]")
{
    const auto shifted = [] (const Factory& engine, float semitones)
    {
        auto device = prepared (withDefaults (withDefaults (engine, plain), { { "shift", semitones } }));
        const NoteEvent key { .noteId = 1, .pitch = 43, .velocity = 1 };
        const auto out = inTime (*device, sungAt (50).audio, std::span (&key, 1));
        return 12.0 * std::log2 (vowelShift (out.left, sungAt (43).audio.left, pitchToHz (43.0), rate));
    };

    for (auto& engine : { withDefaults (create, { { "bands", 40 }, { "whiten", 100 } }), createMouth })
        for (float semitones : { -5.0f, 5.0f })
            CHECK (shifted (engine, semitones) == Approx (semitones).margin (1.0));
}

TEST_CASE ("vocoder is silent without a voice", "[dsp][vocoder]")
{
    for (auto& engine : { create, createMouth })
    {
        auto device = prepared (engine);
        const NoteEvent key { .noteId = 1, .pitch = 48 };
        const auto out = inTime (*device, Stereo (48000), std::span (&key, 1));
        CHECK (powerOf (out.left) < 1.0e-9);

        // And the voice falls silent quickly after a word.
        const SungNote word { .start = 0.1, .length = 0.4, .pitch = 50 };
        device->reset();
        const auto spoken = inTime (*device, Singer {}.sing (std::span (&word, 1), 1.5).audio, std::span (&key, 1));
        CHECK (powerOf (std::span (spoken.left).subspan (45000, 4800)) / 4800 < 5.0e-6);
        CHECK (powerOf (std::span (spoken.left).subspan (14400, 4800)) / 4800 > 1.0e-4);
    }
}

TEST_CASE ("until a note arrives, vocoder plays what fits the key", "[dsp][vocoder]")
{
    const auto levels = [] (float idle, Transport song, std::initializer_list<double> pitches, bool withNote = false)
    {
        auto device = prepared (withDefaults (create, { { "consonants", 0 }, { "noise", 0 }, { "detune", 0 }, { "whiten", 100 }, { "idle", idle } }));
        auto audio = noise (0.2f, 240000);
        const NoteEvent key { .noteId = 9, .pitch = 47 };
        for (std::size_t at = 0; at < audio.size(); at += 480)
        {
            Block block { audio.left.data() + at, audio.right.data() + at, 480 };
            block.transport = song;
            if (withNote && at == 0) block.events = std::span (&key, 1);
            device->process (block);
        }
        audio.left.erase (audio.left.begin(), audio.left.begin() + 24000);
        std::vector<double> found;
        for (double pitch : pitches) found.push_back (levelAt (audio.left, pitchToHz (pitch), rate));
        return found;
    };

    Transport inA;
    inA.keyRoot = 9;
    inA.keyNotes = findScale ("minor")->notes;
    const auto chord = levels (3, inA, { 45, 52, 60, 61, 48.5 });
    CHECK (chord[0] > chord[4] + 8);
    CHECK (chord[1] > chord[4] + 8);
    CHECK (chord[2] > chord[3] + 15);           // minor

    const auto root = levels (1, inA, { 45, 52 });
    CHECK (root[0] > root[1] + 15);

    const auto played = levels (3, inA, { 47, 45 }, true);
    CHECK (played[0] > played[1] + 15);
    CHECK (levels (0, inA, { 45 })[0] < -100);
}

TEST_CASE ("consonants come through as they were spoken", "[dsp][vocoder]")
{
    const SungNote word { .start = 0.3, .length = 0.8, .pitch = 50, .startsWithS = true };
    const auto input = Singer {}.sing (std::span (&word, 1), 1.3).audio;

    for (auto& engine : { create, createMouth })
    {
        auto device = prepared (withDefaults (engine, { { "idle", 0 }, { "consonants", 100 } }));
        const auto out = inTime (*device, input);
        const auto change = [&] (std::size_t from, std::size_t count) { return 10.0 * std::log10 (powerOf (std::span (out.left).subspan (from, count)) / powerOf (std::span (input.left).subspan (from, count))); };
        CHECK (change (11500, 2400) > -3.0);
        CHECK (change (24000, 20000) < -35.0);
    }
}

TEST_CASE ("a frozen vowel stays", "[dsp][vocoder]")
{
    for (auto& engine : { create, createMouth })
    {
        auto device = prepared (withDefaults (engine, { { "idle", 1 } }));
        auto voice = sungAt (50).audio;
        const auto play = [&] (Stereo& audio) { run (*device, audio, 256); };
        Stereo first (36000), then (96000);
        std::copy_n (voice.left.begin(), 36000, first.left.begin());
        std::copy_n (voice.right.begin(), 36000, first.right.begin());
        play (first);
        const double before = powerOf (std::span (first.left).last (4800));
        set (*device, "freeze", 1);
        play (then);
        CHECK (10.0 * std::log10 (powerOf (std::span (then.left).last (4800)) / before) == Approx (0.0).margin (4.0));
    }
}

TEST_CASE ("vocoder delays little and costs little", "[dsp][vocoder]")
{
    const auto input = sungAt (50).audio;

    for (double sampleRate : { 44100.0, 48000.0, 96000.0 })
    {
        CHECK (prepared (create, { .sampleRate = sampleRate })->latencySamples() == 0);
        const double ms = 1000.0 * prepared (createMouth, { .sampleRate = sampleRate })->latencySamples() / sampleRate;
        std::cout << "mouth delays by " << ms << " ms at " << sampleRate << "\n";
        CHECK (ms < 18.0);
    }

    for (auto& engine : { withDefaults (create, { { "bands", 40 }, { "source", 1 } }), withDefaults (create, { { "bands", 40 } }), createMouth })
    {
        auto device = prepared (engine);
        const double cost = cpuPercentOf (*device, input, rate);
        std::cout << "vocoder costs " << cost << " %\n";
        CHECK (cost < 8.0);
    }
}
