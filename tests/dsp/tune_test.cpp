#include "EffectMeasurements.h"
#include "SungMeasurements.h"
#include "dsp/devices/tune/TuneDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <iostream>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
constexpr double rate = 48000;
constexpr float natural = 0, live = 1;

const Factory create = [] { return std::make_unique<TuneDevice>(); };

/** Plays a sound through and takes the latency away, so that times agree with those of the input. */
Stereo tuned (const Stereo& input, std::vector<Setting> settings, std::span<const NoteEvent> notes = {})
{
    auto device = prepared (create);
    for (auto& s : settings) set (*device, s.id, s.value);
    device->prepare ({ rate, 512 });
    return inTime (*device, input, notes);
}

SungNote held (double pitch, Vowel vowel = vowelAh)
{
    return { .start = 0.1, .length = 1.2, .pitch = pitch, .glideFrom = -0.3, .vibratoCents = 20, .vowel = vowel };
}
}

TEST_CASE ("tune passes the common checks", "[dsp][tune]")
{
    checkCommon (create);
    checkCommon (withDefaults (create, { { "engine", live }, { "retune", 0 }, { "transpose", 7 } }));
    checkCommon (withDefaults (create, { { "retune", 0 }, { "transpose", -12 }, { "formant", -5 }, { "vibrato", 40 } }));
}

TEST_CASE ("no setting of tune clicks", "[dsp][tune]")
{
    // These change the pitch or the vowel by design, and faster waves are rougher.
    const std::string_view excluded[] { "transpose", "formant" };
    for (float engine : { 0.0f, 1.0f })
    {
        const Setting settings[] { { "engine", engine } };
        INFO ("engine " << engine);
        checkNoClicks (create, excluded, settings);
    }
}

TEST_CASE ("a sung voice is measured within a few cents, without octave errors", "[dsp][tune]")
{
    int readings = 0, wrong = 0, missed = 0;
    std::vector<double> cents;

    for (auto vowel : { vowelAh, vowelEe, vowelOo })
        for (double pitch = 40; pitch < 79.5; pitch += 2.3)
        {
            const SungNote note { .start = 0.1, .length = 1.0, .pitch = pitch, .glideFrom = -2, .vibratoCents = 40, .vowel = vowel };
            const auto sung = Singer { .breathDb = -20 }.sing (std::span (&note, 1), 1.2);
            VoicePitchTracker tracker;
            tracker.prepare (rate, { 70, 1100 });

            for (auto x : sung.audio.left)
            {
                if (! tracker.push (x)) continue;
                const auto& r = tracker.reading();
                if (r.time < 0.16 * rate || r.time > 1.06 * rate) continue;
                ++readings;
                if (! r.isVoiced) { ++missed; continue; }
                const double off = std::abs (centsBetween (rate / r.period, sung.hertz[(std::size_t) r.time]));
                if (off > 600) ++wrong;
                else           cents.push_back (off);
            }
        }

    std::sort (cents.begin(), cents.end());
    std::cout << "pitch: " << readings << " readings, half within " << cents[cents.size() / 2] << " cents, 95 % within " << cents[cents.size() * 95 / 100]
              << ", " << wrong << " octave errors, " << missed << " missed\n";
    CHECK (wrong * 200 < readings);
    CHECK (missed * 100 < readings);
    CHECK (cents[cents.size() / 2] < 3.0);
    CHECK (cents[cents.size() * 95 / 100] < 8.0);
}

TEST_CASE ("with a retune of 0 the voice lands on the note", "[dsp][tune]")
{
    for (float engine : { 0.0f, 1.0f })
        for (double pitch : { 45.3, 52.3, 57.7, 64.3, 72.35 })
        {
            const auto note = held (pitch);
            const auto sung = Singer {}.sing (std::span (&note, 1), 1.4);
            const auto out = tuned (sung.audio, { { "retune", 0 }, { "engine", engine } });
            const auto found = pitchesOf (out.left, rate, 0.3, 1.2);
            INFO ("engine " << engine << ", pitch " << pitch << ", " << found.size());
            const double wanted = std::round (pitch);
            CHECK (std::abs (meanOf (found) - wanted) < 0.02);

            // The vibrato is gone.
            CHECK (rangeOf (found) < (engine == 0.0f ? 0.10 : 0.16));
            std::cout << (engine == 0 ? "natural at " : "live at ") << pitch << ": mean " << 100 * (meanOf (found) - wanted) << " cents, range " << 100 * rangeOf (found) << "\n";
        }
}

TEST_CASE ("the pitch settles in three times the retune time", "[dsp][tune]")
{
    const SungNote note { .start = 0.1, .length = 1.5, .pitch = 57.4 };
    const auto sung = Singer {}.sing (std::span (&note, 1), 1.7);
    const auto out = tuned (sung.audio, { { "retune", 100 } });
    CHECK (57.0 - meanOf (pitchesOf (out.left, rate, 0.19, 0.21)) == Approx (-0.4 * std::exp (-1.0)).margin (0.05));
    CHECK (std::abs (57.0 - meanOf (pitchesOf (out.left, rate, 0.41, 0.45))) < 0.05);
}

TEST_CASE ("humanize and flex leave held notes their movement", "[dsp][tune]")
{
    const SungNote note { .start = 0.1, .length = 1.6, .pitch = 57, .vibratoCents = 40 };
    const auto sung = Singer {}.sing (std::span (&note, 1), 1.8);
    const auto movement = [&] (std::vector<Setting> settings) { return rangeOf (pitchesOf (tuned (sung.audio, settings).left, rate, 0.9, 1.6)); };
    const double plain = movement ({ { "amount", 0 } });
    CHECK (plain == Approx (0.8).margin (0.06));
    CHECK (movement ({ { "retune", 20 } }) < 0.7 * plain);
    CHECK (movement ({ { "retune", 20 }, { "humanize", 100 } }) > 0.9 * plain);
    CHECK (movement ({ { "retune", 0 }, { "flex", 50 } }) > 0.95 * plain);
}

TEST_CASE ("tune sings what the key and the played notes allow", "[dsp][tune]")
{
    const auto note = held (61.2);          // near C#
    const auto sung = Singer {}.sing (std::span (&note, 1), 1.4);
    const auto end = [&] (std::vector<Setting> settings, Transport song = {}, std::vector<NoteEvent> notes = {})
    {
        settings.push_back ({ "retune", 0 });
        auto device = prepared (create);
        for (auto& s : settings) set (*device, s.id, s.value);
        auto audio = sung.audio;
        for (std::size_t at = 0; at < audio.size(); at += 480)
        {
            Block block { audio.left.data() + at, audio.right.data() + at, (int) std::min<std::size_t> (480, audio.size() - at) };
            block.transport = song;
            if (at == 0) block.events = notes;
            device->process (block);
        }
        return meanOf (pitchesOf (audio.left, rate, 0.5, 1.1));
    };

    Transport inC;
    inC.keyNotes = findScale ("major")->notes;
    const NoteEvent low { .noteId = 1, .pitch = 43 }, high { .noteId = 2, .pitch = 69 };

    CHECK (end ({}) == Approx (61).margin (0.03));
    CHECK (end ({}, inC) == Approx (62).margin (0.03));
    CHECK (end ({ { "follow", 0 } }, inC) == Approx (61).margin (0.03));
    CHECK (end ({ { "noteD", 0 } }, inC) == Approx (60).margin (0.03));
    CHECK (end ({ { "follow", 0 }, { "root", 9 }, { "scale", 0 }, { "noteCs", 0 } }, inC) == Approx (62).margin (0.03));
    CHECK (end ({}, inC, { low }) == Approx (67).margin (0.03));                          // the nearest G
    CHECK (end ({}, inC, { low, high }) == Approx (57).margin (0.03));                    // A is nearer than G
    CHECK (end ({ { "played", 2 } }, inC, { high }) == Approx (69).margin (0.03));
    CHECK (end ({ { "played", 2 } }, inC, { high, { .type = NoteEvent::Type::pitchBend, .bendSemitones = -2 } }) == Approx (67).margin (0.03));
    CHECK (end ({ { "played", 0 } }, inC, { high }) == Approx (62).margin (0.03));
    CHECK (end ({ { "reference", 452.9f } }) == Approx (61.5).margin (0.03));
}

TEST_CASE ("the natural engine keeps the vowel and the live one moves it", "[dsp][tune]")
{
    for (auto vowel : { vowelAh, vowelEe })
        for (float semitones : { -5.0f, 5.0f })
        {
            const SungNote note { .start = 0.1, .length = 1.2, .pitch = 48, .vowel = vowel }, moved { .start = 0.1, .length = 1.2, .pitch = 48 + semitones, .vowel = vowel };
            const auto sung = Singer { .breathDb = -80 }.sing (std::span (&note, 1), 1.4), other = Singer { .breathDb = -80 }.sing (std::span (&moved, 1), 1.4);
            const auto by = [&] (std::vector<Setting> settings)
            {
                settings.push_back ({ "retune", 0 });
                settings.push_back ({ "transpose", semitones });
                const auto out = tuned (sung.audio, settings);
                return vowelShift (out.left, other.audio.left, pitchToHz (48 + semitones), rate);
            };

            const double ratio = std::exp2 (semitones / 12.0);
            const double kept = by ({}), changed = by ({ { "formant", 3 } }), carried = by ({ { "engine", live } });
            std::cout << "vowel by " << semitones << " st: natural x" << kept << ", with formant +3 x" << changed << ", live x" << carried << "\n";
            CHECK (kept == Approx (1.0).margin (0.02));
            CHECK (changed == Approx (std::exp2 (0.25)).margin (0.04));
            CHECK (carried == Approx (ratio).margin (0.03));
        }
}

TEST_CASE ("without a correction, tune gives back what it gets", "[dsp][tune]")
{
    const SungNote notes[] { { .start = 0.2, .length = 0.7, .pitch = 50.4, .glideFrom = -3, .vibratoCents = 60, .startsWithS = true },
                             { .start = 1.0, .length = 0.7, .pitch = 63.2, .glideFrom = 2, .vowel = vowelEe, .startsWithS = true } };
    const auto sung = Singer {}.sing (notes, 2.0);

    for (float engine : { 0.0f, 1.0f })
    {
        const auto out = tuned (sung.audio, { { "engine", engine }, { "amount", 0 } });
        CHECK (differenceDb (sung.audio, out) < -80.0);
    }
}

TEST_CASE ("consonants, noise and silence pass as they are", "[dsp][tune]")
{
    const SungNote notes[] { { .start = 0.4, .length = 0.5, .pitch = 57.4, .startsWithS = true } };
    const auto sung = Singer {}.sing (notes, 1.2);

    for (float engine : { 0.0f, 1.0f })
    {
        const auto out = tuned (sung.audio, { { "engine", engine }, { "retune", 0 } });
        const auto worst = [&] (double from, double to)
        {
            float most = 0;
            for (auto n = (std::size_t) (from * rate); n < (std::size_t) (to * rate); ++n) most = std::max (most, std::abs (out.left[n] - sung.audio.left[n]));
            return gainToDb (most);
        };
        CHECK (worst (0.3, 0.385) < -90.0);
        CHECK (worst (0.97, 1.15) < -90.0);

        const auto hiss = noise (0.25f, 96000);
        CHECK (differenceDb (hiss, tuned (hiss, { { "engine", engine }, { "retune", 0 }, { "transpose", 12 } })) < -90.0);
    }
}

TEST_CASE ("tune does nothing ugly to chords, drums and dirty voices", "[dsp][tune]")
{
    struct Case { std::string_view name; Stereo audio; };
    std::vector<Case> cases;

    const SungNote chord[] { { .start = 0.05, .length = 1.8, .pitch = 48.2 }, { .start = 0.05, .length = 1.8, .pitch = 52.1, .vowel = vowelEe }, { .start = 0.05, .length = 1.8, .pitch = 55.3, .vowel = vowelOo } };
    cases.push_back ({ "three voices", Singer {}.sing (chord, 2.0).audio });
    const SungNote pair[] { { .start = 0.05, .length = 1.8, .pitch = 57.3 }, { .start = 0.05, .length = 1.8, .pitch = 57.6 } };
    cases.push_back ({ "a doubled voice", Singer {}.sing (pair, 2.0).audio });
    const SungNote rough[] { { .start = 0.05, .length = 1.8, .pitch = 50.3, .vibratoCents = 40 } };
    cases.push_back ({ "a hoarse voice", Singer { .breathDb = -6, .jitterCents = 40 }.sing (rough, 2.0).audio });
    cases.push_back ({ "a voice in a noisy room", Singer { .breathDb = 0 }.sing (rough, 2.0).audio });

    auto drums = noise (0.4f, 96000);
    for (std::size_t n = 0; n < drums.size(); ++n)
    {
        const double t = (double) (n % 12000) / rate;
        const auto kick = (float) (0.7 * std::exp (-t * 14) * std::sin (twoPi * (50 * t + 4 * (1 - std::exp (-t * 40)))));
        drums.left[n] = drums.right[n] = kick + drums.left[n] * (float) std::exp (-t * 60);
    }
    cases.push_back ({ "drums", drums });

    for (auto& c : cases)
        for (float engine : { 0.0f, 1.0f })
        {
            const auto out = tuned (c.audio, { { "engine", engine }, { "retune", 0 } });
            const double level = levelChange (c.audio.left, out.left), rough1 = roughness (c.audio.left), rough2 = roughness (out.left), dip = worstDip (c.audio.left, out.left, rate);
            std::cout << c.name << (engine == 0 ? ", natural" : ", live") << ": level " << level << " dB, roughness x" << rough2 / rough1 << ", worst 20 ms " << dip << " dB\n";
            INFO (c.name << ", engine " << engine);
            CHECK (std::abs (level) < 1.0);
            CHECK (rough2 < 1.5 * rough1);
            CHECK (std::abs (dip) < 6.0);
        }
}

TEST_CASE ("tune keeps the stereo picture", "[dsp][tune]")
{
    const auto note = held (57.4);
    auto sung = Singer { .breathDb = -80 }.sing (std::span (&note, 1), 1.4);
    for (auto& x : sung.audio.right) x *= -0.5f;
    const auto out = tuned (sung.audio, { { "retune", 0 } });
    float worst = 0;
    for (std::size_t n = 0; n < out.size(); ++n) worst = std::max (worst, std::abs (out.right[n] + 0.5f * out.left[n]));
    CHECK (worst < 1.0e-4f);
    CHECK (meanOf (pitchesOf (out.left, rate, 0.4, 1.1)) == Approx (57).margin (0.03));
}

TEST_CASE ("tune reports a delay short enough to sing through, and costs little", "[dsp][tune]")
{
    const auto milliseconds = [] (float engine, float range)
    {
        auto device = prepared (withDefaults (create, { { "engine", engine }, { "range", range } }));
        return 1000.0 * device->latencySamples() / rate;
    };

    std::cout << "tune delays by ";
    for (float engine : { 0.0f, 1.0f }) for (float range : { 0.0f, 1.0f, 2.0f, 3.0f }) std::cout << milliseconds (engine, range) << " ";
    CHECK (milliseconds (natural, 0) < 30.0);
    CHECK (milliseconds (live, 0) < 12.0);
    CHECK (milliseconds (live, 3) < 6.0);

    for (float engine : { 0.0f, 1.0f })
    {
        const auto note = held (57.4);
        auto device = prepared (withDefaults (create, { { "engine", engine }, { "retune", 0 }, { "transpose", 3 } }));
        const double cost = cpuPercentOf (*device, Singer {}.sing (std::span (&note, 1), 1.4).audio, rate);
        std::cout << "ms, cost " << cost << " % ";
        CHECK (cost < 4.0);
    }
    std::cout << "\n";
}
