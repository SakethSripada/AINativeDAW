#include "SyntheticSinger.h"
#include "dsp/pitch/VoicePitchTracker.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

namespace
{
constexpr double rate = 48000;

struct Readings { int all = 0, wrong = 0, unvoiced = 0; };

/** What a tracker says about one note while it is held. */
Readings follow (const Singer& singer, const SungNote& note, VoiceRange range = { 70, 1100 })
{
    const auto sung = singer.sing (std::span (&note, 1), note.start + note.length + 0.1);
    VoicePitchTracker tracker;
    tracker.prepare (rate, range);
    Readings found;

    for (auto x : sung.audio.left)
    {
        if (! tracker.push (x)) continue;
        const auto& r = tracker.reading();
        if (r.time < (note.start + 0.1) * rate || r.time > (note.start + note.length - 0.05) * rate) continue;
        ++found.all;
        if (! r.isVoiced)                                                                                   ++found.unvoiced;
        else if (std::abs (centsBetween (rate / r.period, sung.hertz[(std::size_t) r.time])) > 300)         ++found.wrong;
    }

    return found;
}
}

TEST_CASE ("a loud second harmonic is not taken for the note", "[dsp][tune]")
{
    // Without a glide into the note, as that would show the tracker the way.
    for (double hertz : { 262.0, 330.0, 392.0, 440.0 })
        for (double vibrato : { 0.0, 40.0 })
        {
            const Vowel belted { { 2 * hertz, 1700, 2700, 3500 } };
            const auto found = follow ({}, { .start = 0.05, .length = 0.8, .pitch = 69 + 12 * std::log2 (hertz / 440), .vibratoCents = vibrato, .vowel = belted });
            INFO (hertz << " Hz, vibrato " << vibrato);
            CHECK (found.wrong == 0);
            CHECK (found.unvoiced == 0);
        }

    for (double pitch : { 64.4, 65.4 })
        for (double breath : { -45.0, -25.0 })
            CHECK (follow ({ .breathDb = breath }, { .start = 0.05, .length = 0.8, .pitch = pitch, .vibratoCents = 20 }).wrong == 0);
}

TEST_CASE ("a low, rough voice is followed without gaps", "[dsp][tune]")
{
    // Which periods stumble is a matter of luck, so it sings many times.
    Readings together;

    for (unsigned seed = 1; seed <= 10; ++seed)
        for (double pitch : { 38.0, 41.0, 45.0 })
            for (double lowest : { 60.0, 70.0 })
            {
                const Singer rough { .breathDb = -30, .jitterCents = 20, .seed = seed };
                const auto found = follow (rough, { .start = 0.05, .length = 1.9, .pitch = pitch, .vibratoCents = 20 }, { lowest, 520 });
                INFO ("seed " << seed << ", pitch " << pitch << " from " << lowest << " Hz: " << found.unvoiced << " of " << found.all);
                CHECK (found.unvoiced <= 10);           // 40 ms
                CHECK (found.wrong == 0);
                together.all += found.all;
                together.unvoiced += found.unvoiced;
            }

    INFO (together.unvoiced << " of " << together.all);
    CHECK (together.unvoiced * 500 < together.all);
}

TEST_CASE ("a voice that is a little rough is never taken for the octave below", "[dsp][tune]")
{
    // By chance, two of its periods are often more like the next two than one is like the next.
    for (unsigned seed = 1; seed <= 10; ++seed)
        for (double lowest : { 60.0, 70.0 })
        {
            const auto found = follow ({ .breathDb = -30, .jitterCents = 10, .seed = seed }, { .start = 0.05, .length = 1.9, .pitch = 50, .vibratoCents = 20 }, { lowest, 520 });
            INFO ("seed " << seed << " from " << lowest << " Hz");
            CHECK (found.wrong == 0);
            CHECK (found.unvoiced == 0);
        }
}

TEST_CASE ("a note is over when the consonant after it begins", "[dsp][tune]")
{
    for (double pitch : { 40.0, 52.0, 64.0 })
        for (unsigned seed = 1; seed <= 10; ++seed)
        {
            const SungNote note { .start = 0.05, .length = 0.5, .pitch = pitch };
            auto audio = Singer { .seed = seed }.sing (std::span (&note, 1), 0.9).audio.left;
            std::mt19937 random (seed + 100);
            for (auto n = (std::size_t) (0.55 * rate); n < audio.size(); ++n) audio[n] = 0.1f * (float) daw::test::normal (random);

            VoicePitchTracker tracker;
            tracker.prepare (rate, { 70, 1100 });
            double last = 0;
            for (auto x : audio)
                if (tracker.push (x) && tracker.reading().isVoiced) last = tracker.reading().time / rate;

            INFO ("pitch " << pitch << ", seed " << seed);
            CHECK (last > 0.5);
            CHECK (last < 0.58);
        }
}
