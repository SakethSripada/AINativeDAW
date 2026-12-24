#include "SessionFixture.h"
#include "model/MusicalKey.h"
#include "model/Patterns.h"

using namespace daw;
using namespace daw::commands;

namespace
{
struct Fixture : daw::test::SessionFixture
{
    /** The samples at which notes of a pitch start, at 48 kHz. */
    std::vector<int> samplesOf (int pitch, int blockSize = 512)
    {
        std::vector<int> samples;
        for (auto& e : render (session.project(), { .blockSize = blockSize, .sampleRate = 48000 }))
            if (e.pitch == pitch) samples.push_back (juce::roundToInt (e.seconds * 48000.0));
        return samples;
    }
};
}

TEST_CASE_METHOD (Fixture, "swing moves only the second sixteenths and leaves the kick where it is", "[commands][swing]")
{
    // At 120 a sixteenth has 6000 samples, so 50 % is 1500.
    run ("k = track.add('Kick'); h = track.add('Hat'); k.root = C1; h.root = D1\n"
         "g = track.group('Drums', [k, h]); clip.add(g, at=1, len=2bar, notes='Kick: 1 1.25 3 3.75; Hat: 1..4.75/.25')");
    const auto written = get ("pat1.notes");
    const auto straight = samplesOf (26);
    run ("song.swing = 50; t1.swing = 0");
    CHECK (get ("pat1.notes") == written);
    CHECK (get ("song").find (" swing=50%") != std::string::npos);
    CHECK (contains (get ("t1"), "swing=0%"));

    for (int size : { 512, 64, 333 })
    {
        INFO ("block size " << size);
        const auto kicks = samplesOf (24, size), hats = samplesOf (26, size);
        REQUIRE (hats.size() == 32);
        REQUIRE (kicks.size() == 8);
        for (std::size_t i = 0; i < 32; ++i) CHECK (std::abs (hats[i] - straight[i] - (i % 2 != 0 ? 1500 : 0)) <= 1);
        CHECK (kicks[1] == 6000);
        CHECK (kicks[3] == 48000 + 18000);
    }

    // A pattern of its own, eighths, and back.
    run ("pat1.swing = 100");
    CHECK (std::abs (samplesOf (26)[1] - 9000) <= 1);
    run ("pat1.swing = song; song.swingStep = 1/8");
    const auto eighths = samplesOf (26);
    CHECK (std::abs (eighths[2] - 15000) <= 1);
    CHECK (std::abs (eighths[4] - 24000) <= 1);
    run ("t2.swing = 200");
    CHECK (std::abs (samplesOf (26)[2] - 18000) <= 1);
    CHECK (contains (errorFrom ("song.swing = 120"), "outside 0..100%"));
    CHECK (contains (errorFrom ("pat1.swing = lots"), "or song"));
}

TEST_CASE_METHOD (Fixture, "what listens to notes hears them where they swing", "[commands][swing]")
{
    run ("k = track.add('Kick'); clip.add(k, at=1, len=2bar, notes='1 1.25:.25 4.75:.25'); song.swing = 100");
    const auto& track = *te::getAudioTracks (session.project().edit())[0];
    const auto hits = patterns::hitsOn (track);
    REQUIRE (hits.size() == 6);
    CHECK (hits[1] == 960 + 480);

    // The last one doesn't leave the pattern, and ends with it.
    const auto notes = patterns::notesOn (track);
    CHECK (notes[2].start == 15360 - 480);
    CHECK (notes[2].end == 15360);
    CHECK (patterns::writtenNotesOn (track)[2].start == 15360 - 960);
}

TEST_CASE_METHOD (Fixture, "a groove is taken from a clip and played by another", "[commands][swing]")
{
    run ("h = track.add('Hat'); s = track.add('Shaker'); s.root = E1\n"
         "a = clip.add(h, at=1, notes='1v100 1.3v50 2v100 2.3v50'); b = clip.add(s, at=1, notes='1 1.25 1.5')");
    run ("groove.take(pat1, to=pat2)");
    CHECK (get ("pat2.groove") == "pat2.groove=\"0/133 20/67 0 0 0/133 20/67 0 0 0 0 0 0 0 0 0 0\"");
    CHECK (contains (get ("pat2"), "groove=own"));
    CHECK (std::abs (samplesOf (28)[1] - 7200) <= 1);

    // A groove goes before a swing, and none brings the swing back.
    run ("pat2.swing = 50");
    CHECK (std::abs (samplesOf (28)[1] - 7200) <= 1);
    run ("pat2.groove = none");
    CHECK (std::abs (samplesOf (28)[1] - 7500) <= 1);

    run ("groove.take(pat1); pat2.swing = song");
    CHECK (std::abs (samplesOf (28)[1] - 7200) <= 1);
    CHECK (contains (errorFrom ("groove.take(pat1, track=t2)"), "no notes to take"));
    REQUIRE (session.undo());
    CHECK (std::abs (samplesOf (28)[1] - 7500) <= 1);
}

TEST_CASE_METHOD (Fixture, "note tools as commands", "[commands][writing]")
{
    run ("k = track.add('Keys'); p = pattern.add(k, len=1bar, notes='C4@1.1:1 E4@2.9:1'); notes.quantise(p, grid=1, strength=50%)");
    CHECK (get ("pat1.notes") == "C4@1.05:1 E4@2.95:1");

    run ("notes.set(pat1, 'A3@1:1 F3@3:1'); song.key = Am; notes.chord(pat1, inKey=on)");
    CHECK (get ("pat1.notes") == "[A3 C4 E4]@1:1 [F3 A3 C4]@3:1");
    run ("notes.strum(pat1, time=1/8, stroke=down, where='beat<2')");
    CHECK (contains (get ("pat1.notes"), "E4@1:1"));
    CHECK (contains (get ("pat1.notes"), "[F3 A3 C4]@3:1"));
    REQUIRE (session.undo());
    CHECK (get ("pat1.notes") == "[A3 C4 E4]@1:1 [F3 A3 C4]@3:1");

    run ("notes.set(pat1, 'C4@1:1 C4@3:.5'); notes.legato(pat1); notes.chop(pat1, len=1, where='beat<3')");
    CHECK (get ("pat1.notes") == "Keys(1): 1 2 3:2");
    run ("notes.flam(pat1, time=1/8, where='beat=2')");
    INFO (get ("pat1.notes"));
    CHECK (contains (get ("pat1.notes"), "1.875:.125v50"));

    CHECK (contains (errorFrom ("notes.chord(pat1, type=what)"), "'what' is not a chord; those are maj min"));
    CHECK (contains (errorFrom ("notes.strum(pat1, stroke=left)"), "should be up, down or alternate"));
    CHECK (contains (errorFrom ("notes.chop(pat1, len=0.001)"), "1/64"));
    CHECK (contains (errorFrom ("song.key = ''; notes.chord(pat1, inKey=on)"), "the song has no key"));
}

TEST_CASE_METHOD (Fixture, "keys know the shared scales", "[model][scales]")
{
    const auto dorian = MusicalKey::parse ("D dorian");
    REQUIRE (dorian);
    CHECK (dorian->toText() == "D dorian");
    CHECK (dorian->name() == "D dorian");
    CHECK (dorian->isMinor);
    CHECK (dorian->contains (71));
    CHECK_FALSE (dorian->contains (70));
    CHECK (MusicalKey::parse ("F# harmonic minor")->toText() == "F# harmonicMinor");
    CHECK (MusicalKey::parse ("A minor")->toText() == "Am");
    CHECK_FALSE (MusicalKey::parse ("A something"));
    CHECK (&MusicalKey { 0, false }.scale() == dsp::findScale ("major"));

    const auto& seventh = *dsp::findChord ("m7");
    CHECK (chordIntervals (60, seventh) == std::vector { 0, 3, 7, 10 });
    CHECK (chordIntervals (60, seventh, MusicalKey { 0, false }) == std::vector { 0, 4, 7, 11 });
    CHECK (chordIntervals (61, seventh, MusicalKey { 0, false }) == std::vector { -1, 3, 6, 10 });
}

TEST_CASE_METHOD (Fixture, "a second strum says why nothing happens", "[commands][writing]")
{
    run ("k = track.add('Keys'); p = pattern.add(k, notes='[A3 C4 E4]@1:4')");
    CHECK (run ("notes.strum(pat1, time=1/8)").notices.empty());
    const auto notices = run ("notes.strum(pat1, time=1)").notices;
    REQUIRE (notices.size() == 1);
    CHECK (contains (notices.front(), "undo first"));
}

TEST_CASE_METHOD (Fixture, "swing is found in help and has to be heard", "[commands][swing]")
{
    CHECK (contains (errorFrom ("song.swing = 0.67"), "write 67"));
    for (auto* name : { "song.swing", "song.swingStep", "pattern.swing", "track.swing" }) CHECK (contains (commands::help ("swing"), name));
    CHECK (contains (commands::help ("track.swing"), "track.swing: How much"));
    CHECK_FALSE (contains (commands::help ("track.swing"), "song.swing:"));
    CHECK (contains (commands::help ("arp"), "The song's swing"));
}
