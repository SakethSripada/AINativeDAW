#include "dsp/SyntheticSong.h"
#include "commands/SessionFixture.h"
#include "audio/FileAnalysis.h"
#include "model/Clips.h"
#include "model/SongTime.h"
#include <catch2/catch_approx.hpp>
#include <ranges>

using namespace daw;
using dsp::test::SyntheticSong;
using Catch::Approx;

namespace
{
constexpr auto beat = notation::ticksPerBeat;

struct Fixture : test::SessionFixture
{
    juce::File folder = juce::File::createTempFile ("fit");
    std::vector<double> beats;

    Fixture()       { REQUIRE (folder.createDirectory()); }
    ~Fixture()      { folder.deleteRecursively(); }

    std::string write (const SyntheticSong::Settings& settings, const juce::String& name = "song.wav")
    {
        const auto song = SyntheticSong::make (settings);
        beats = song.beats;
        const auto file = folder.getChildFile (name);
        test::writeAudio (file, song.audio);
        return file.getFullPathName().toStdString();
    }

    clips::Clip clip (int number)       { return clips::find (session.project(), number); }

    /** Seconds in the file at the start of a bar of the song. */
    double heardAt (int number, int bar)    { return audioclips::timingOf (*clip (number).audio).secondsAt (session.project().toTicks ({ bar })); }
};
}

TEST_CASE_METHOD (Fixture, "a song dropped in plays in the song's tempo and key", "[fit]")
{
    const auto path = write ({ .tempo = 97.3, .root = 6, .isMinor = true, .tuning = -20, .lead = 0.37, .bars = 24, .seed = 3 });
    run ("song.tempo = 104; song.key = 'Am'; t = track.add('Song')");
    const auto outcome = run ("audio.add(t1, '" + path + "', at=3, fit=on)");
    REQUIRE (outcome.notices.size() == 1);
    INFO (outcome.notices.front());
    CHECK (contains (outcome.notices.front(), "F#m"));

    const auto reading = audioclips::readingOf (*clip (1).audio);
    CHECK (reading.followsTempo);
    CHECK_FALSE (reading.loops);
    CHECK (reading.pitch == Approx (3.2).margin (0.05));
    for (int bar = 0; bar < 22; ++bar) CHECK (std::abs (heardAt (1, 3 + bar) - beats[(std::size_t) bar * 4]) < 0.012);

    REQUIRE (session.undo());
    CHECK (clips::all (session.project()).empty());
}

TEST_CASE_METHOD (Fixture, "a recording without a click stays in time once it is fitted", "[fit]")
{
    const auto path = write ({ .tempo = 118, .drift = 0.03, .bars = 24, .seed = 9 });
    run ("song.tempo = 125; t = track.add('Band'); c = audio.add(t, '" + path + "', at=1); audio.fit(c)");
    CHECK (contains (get ("c1.analysis"), "uneven"));
    double worst = 0;
    for (int bar = 1; bar < 23; ++bar) worst = std::max (worst, std::abs (heardAt (1, 1 + bar) - beats[(std::size_t) bar * 4]));
    INFO (worst * 1000.0 << " ms");
    CHECK (worst < 0.02);
    CHECK (contains (get ("c1"), " markers"));
}

TEST_CASE_METHOD (Fixture, "a loop repeats whole bars, and a slow one is counted twice as fast", "[fit]")
{
    const auto path = write ({ .tempo = 82, .root = 0, .lead = 0.2, .bars = 4, .seed = 5 });
    run ("song.tempo = 160; t = track.add('Loop'); c = audio.add(t, '" + path + "', at=1); audio.fit(c)");
    const auto reading = audioclips::readingOf (*clip (1).audio);
    CHECK (reading.loops);
    CHECK (reading.fileTempo == Approx (164).margin (0.5));
    run ("c1.len = 24bar");
    CHECK (clip (1).length == 96 * beat);
    CHECK (std::abs (heardAt (1, 1) - beats[0]) < 0.012);
    CHECK (std::abs (heardAt (1, 5) - beats[8]) < 0.012);
    CHECK (std::abs (heardAt (1, 9) - beats[0]) < 0.012);           // four bars are eight at twice the count
}

TEST_CASE_METHOD (Fixture, "a clip that is fitted into a loop goes round once", "[fit]")
{
    const auto path = write ({ .tempo = 120, .lead = 0.2, .bars = 4, .seed = 5 });
    run ("song.tempo = 90; t = track.add('Loop'); c = audio.add(t, '" + path + "', at=1); audio.fit(c)");
    CHECK (audioclips::readingOf (*clip (1).audio).loops);
    CHECK (clip (1).length == Approx (16 * beat).margin (20));
}

TEST_CASE_METHOD (Fixture, "a clip that starts to follow finds its own tempo and begins on a beat", "[fit]")
{
    const auto path = write ({ .tempo = 97.3, .lead = 0.37, .bars = 24, .seed = 3 });
    run ("song.tempo = 104; t = track.add('Song'); c = audio.add(t, '" + path + "', at=1); c.follow = on");
    CHECK (audioclips::readingOf (*clip (1).audio).fileTempo == Approx (97.3).margin (0.1));
    for (int i = 0; i < 80; ++i)
    {
        const double at = audioclips::timingOf (*clip (1).audio).secondsAt (i * beat);
        CHECK (std::ranges::any_of (beats, [&] (double b) { return std::abs (b - at) < 0.012; }));
    }

    // What somebody has said counts more.
    run ("d = audio.add(t1, '" + path + "', at=60); d.tempo = 90; d.follow = on");
    CHECK (valueOf ("c2.tempo") == "90bpm");
    CHECK (audioclips::readingOf (*clip (2).audio).markers.empty());
}

TEST_CASE_METHOD (Fixture, "warp markers say where beats are, and undo and saving keep them", "[fit]")
{
    const auto path = write ({ .tempo = 100, .bars = 8 });
    run ("song.tempo = 120; t = track.add('Song'); c = audio.add(t, '" + path + "', at=1); c.warp = '1s=1 5s=9 8s=17'");
    CHECK (get ("c1.warp") == "c1.warp=\"1s=1 5s=9 8s=17\"");
    CHECK (get ("c1.follow") == "c1.follow=on");
    run ("c1.offset = 1s");
    CHECK (heardAt (1, 3) == Approx (5.0).margin (0.001));
    CHECK (heardAt (1, 5) == Approx (8.0).margin (0.001));
    CHECK (heardAt (1, 4) == Approx (6.5).margin (0.001));

    run ("clip.split(c1, at=4)");
    CHECK (heardAt (2, 4) == Approx (6.5).margin (0.001));
    run ("clip.move(c2, to=9); song.tempo = 90");
    CHECK (heardAt (2, 10) == Approx (8.0).margin (0.001));

    CHECK (contains (errorFrom ("c1.warp = '1s=1 1.1s=9'"), "tempo would be"));
    CHECK (contains (errorFrom ("c1.warp = 'one=1'"), "is not a marker"));
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (get ("c1.warp") == "c1.warp=\"1s=1 5s=9 8s=17\"");
}

TEST_CASE_METHOD (Fixture, "a warped clip plays each beat on the song's beat", "[fit]")
{
    // Clicks that come faster and faster.
    std::vector<float> audio (44100 * 10);
    std::vector<double> clicks;
    for (double t = 0.5, step = 0.7; t < 9.5; t += step, step *= 0.97) clicks.push_back (t);
    std::string markers;
    for (std::size_t n = 0; n < clicks.size(); ++n)
    {
        for (int i = 0; i < 100; ++i) audio[(std::size_t) (juce::roundToInt (clicks[n] * 44100) + i)] = 0.8f * std::exp (-(float) i / 15.0f) * ((i / 5) % 2 == 0 ? 1.0f : -1.0f);
        markers += juce::String (clicks[n], 5).toStdString() + "s=" + std::to_string (n + 1) + " ";
    }

    const auto file = folder.getChildFile ("clicks.wav");
    test::writeAudio (file, audio);

    run ("song.tempo = 110; t = track.add('Clicks'); c = audio.add(t, '" + file.getFullPathName().toStdString() + "', at=1); c.warp = '" + markers + "'; c.offset = 0.5s; tempo.set(at=3, bpm=140)");
    const auto played = renderAudio (session.project());
    double worst = 0;

    for (std::size_t n = 1; n + 1 < clicks.size(); ++n)
    {
        const double expected = songtime::toTime (session.project().edit(), (notation::Ticks) n * beat).inSeconds();
        const int from = juce::roundToInt ((expected - 0.1) * 44100), end = juce::roundToInt ((expected + 0.1) * 44100);
        int loudest = from;
        for (int i = from; i < end; ++i) if (std::abs (played.getSample (0, i)) > std::abs (played.getSample (0, loudest))) loudest = i;
        worst = std::max (worst, std::abs (loudest / 44100.0 - expected));
    }

    INFO (worst * 1000.0 << " ms over " << clicks.size() << " clicks");
    CHECK (worst < 0.006);
}

TEST_CASE_METHOD (Fixture, "a clip that leads is in the key it gives the song", "[fit]")
{
    const auto path = write ({ .tempo = 100, .root = 9, .isMinor = true, .bars = 24, .seed = 3 });
    run ("song.tempo = 104; song.key = 'Gm'; tempo.set(at=9, bpm=140); t = track.add('Song'); audio.add(t, '" + path + "', at=1, fit=on)");
    REQUIRE (audioclips::readingOf (*clip (1).audio).pitch == Approx (-2));

    const auto notices = run ("audio.lead(c1)").notices;
    CHECK (get ("song.key") == "song.key=Am");
    CHECK (std::abs (audioclips::readingOf (*clip (1).audio).pitch) < 0.1);
    REQUIRE (notices.size() == 2);
    CHECK (notices[0] == "removed the tempo change at 9");
    CHECK (contains (notices[1], "; its pitch is 0st now"));
}

TEST_CASE_METHOD (Fixture, "a fit says when the key in the file's name goes first", "[fit]")
{
    const auto path = write ({ .tempo = 100, .root = 5, .isMinor = true, .bars = 12, .seed = 3 }, "Mix 100bpm Am.wav");
    const auto outcome = run ("song.tempo = 100; song.key = 'Am'; t = track.add('Song'); audio.add(t, '" + path + "', at=1, fit=on)");
    INFO (outcome.notices.front());
    CHECK (contains (outcome.notices.front(), "Fm"));
    CHECK (contains (outcome.notices.front(), "the file's name says Am"));
}

TEST_CASE_METHOD (Fixture, "a song in three gives its bars to the song", "[fit]")
{
    const auto path = write ({ .tempo = 132, .root = 7, .lead = 0.31, .bars = 20, .seed = 5, .beatsPerBar = 3 });
    run ("t = track.add('Waltz'); c = audio.add(t, '" + path + "', at=1); audio.lead(c)");
    CHECK (valueOf ("song.meter") == "3/4");
    CHECK (contains (get ("c1.analysis"), "bars of three beats"));
    for (int bar = 0; bar < 18; ++bar) CHECK (std::abs (heardAt (1, 1 + bar) - beats[(std::size_t) bar * 3]) < 0.012);

    // One in four takes them back.
    const auto four = write ({ .tempo = 120, .bars = 12, .seed = 3 }, "four.wav");
    run ("d = audio.add(t1, '" + four + "', at=40); audio.lead(d)");
    CHECK (valueOf ("song.meter") == "4/4");
}

TEST_CASE_METHOD (Fixture, "a clip that starts between beats keeps its beats on those of the song", "[fit]")
{
    const auto path = write ({ .tempo = 97.3, .lead = 0.37, .bars = 24, .seed = 3 });
    const auto isOnBeats = [&] (int number)
    {
        for (int i = 8; i < 60; ++i)
        {
            const double at = audioclips::timingOf (*clip (number).audio).secondsAt (i * beat);
            CHECK (std::ranges::any_of (beats, [&] (double b) { return std::abs (b - at) < 0.015; }));
        }
    };

    run ("song.tempo = 104; t = track.add('Song'); c = audio.add(t, '" + path + "', at=1); clip.trim(c, start=2.2+400t); c.follow = on");
    isOnBeats (1);
    run ("audio.fit(c1)");
    isOnBeats (1);
    for (int bar = 3; bar < 12; ++bar) CHECK (std::ranges::any_of (std::views::iota (0, 24), [&] (int b) { return std::abs (beats[(std::size_t) b * 4] - heardAt (1, bar)) < 0.015; }));
}

TEST_CASE_METHOD (Fixture, "a loop that starts to follow goes round in whole bars", "[fit]")
{
    const auto path = write ({ .tempo = 110, .lead = 0.37, .bars = 4, .seed = 3 });
    run ("song.tempo = 104; t = track.add('Song'); c = audio.add(t, '" + path + "', at=1); c.loop = on; c.follow = on");
    const auto r = audioclips::readingOf (*clip (1).audio);
    CHECK (r.loopFrom == Approx (beats.front()).margin (0.012));
    CHECK (std::remainder (r.beats().beatsAt (r.loopTo) - r.beats().beatsAt (r.loopFrom), 4.0) == Approx (0).margin (0.01));
    CHECK (r.offset == Approx (r.loopFrom).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "pins and counting anew go by the beats that were found", "[fit]")
{
    const auto path = write ({ .tempo = 110, .lead = 0.37, .bars = 16, .seed = 3 });
    run ("song.tempo = 75; t = track.add('Song'); c = audio.add(t, '" + path + "', at=1)");
    run ("audio.pin(c1, at=" + std::to_string (beats[4]) + "s)");
    CHECK (audioclips::readingOf (*clip (1).audio).fileTempo == Approx (55).margin (1));        // counted half as fast, which is nearer to 75
    REQUIRE (session.undo());

    run ("audio.recount(c1, by=half); c1.follow = on");
    const auto r = audioclips::readingOf (*clip (1).audio);
    CHECK (r.fileTempo == Approx (55).margin (0.1));
    REQUIRE (r.markers.size() == 1);
    CHECK (r.markers.front().seconds == Approx (beats.front()).margin (0.012));
}

TEST_CASE_METHOD (Fixture, "a song in three that leads stays on a bar", "[fit]")
{
    const auto path = write ({ .tempo = 120, .bars = 16, .seed = 4, .beatsPerBar = 3 });
    run ("t = track.add('Waltz'); c = audio.add(t, '" + path + "', at=6); k = track.add('K'); d = clip.add(k, at=2, notes='1')");
    const auto outcome = run ("audio.lead(c1)");
    const auto bars = session.project().bars();
    CHECK (bars.changes().front().meter.top == 3);
    CHECK (bars.startOf (bars.barAt (clip (1).start)) == clip (1).start);
    CHECK (contains (outcome.notices.front(), "1 other clip doesn't start on a bar"));
}
