#include "commands/MashupPlan.h"
#include "commands/SessionFixture.h"
#include "dsp/SyntheticSong.h"
#include "model/Clips.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using commands::MashupPart;
using commands::planMashup;
using dsp::test::SyntheticSong;
using Catch::Approx;

namespace
{
constexpr auto beat = notation::ticksPerBeat, bar = 4 * beat;

MusicalKey key (const char* text)       { return *MusicalKey::parse (text); }

struct Fixture : test::SessionFixture
{
    juce::File folder = juce::File::createTempFile ("mashup");
    std::vector<double> beats;

    Fixture()       { REQUIRE (folder.createDirectory()); }
    ~Fixture()      { folder.deleteRecursively(); }

    std::string write (const SyntheticSong::Settings& settings, const juce::String& name)
    {
        const auto song = SyntheticSong::make (settings);
        beats = song.beats;
        test::writeAudio (folder.getChildFile (name), song.audio);
        return folder.getChildFile (name).getFullPathName().toStdString();
    }

    /** Seconds in the file at the start of a bar of the song. */
    double heardAt (int clip, int barNumber)    { return audioclips::timingOf (*clips::find (session.project(), clip).audio).secondsAt (session.project().toTicks ({ barNumber })); }
};
}

TEST_CASE ("a mix takes the tempo and key that change its songs least", "[mashup]")
{
    // One of the three is the odd one out.
    const auto three = planMashup ({ { 100, key ("Am") }, { 126, key ("Cm") }, { 124, key ("Cm") } });
    CHECK (three.tempo == 124);
    CHECK (three.key->toText() == "Cm");
    CHECK (three.changes[0].semitones == 3);
    CHECK (three.changes[0].speed == Approx (1.24));
    CHECK (three.changes[2].semitones == 0);

    // Counted twice as fast, and with the same notes, two songs fit as they are.
    const auto same = planMashup ({ { 70, key ("Am") }, { 140, key ("C") } });
    CHECK (same.changes[0].speed == Approx (1));
    CHECK (same.changes[1].speed == Approx (1));
    CHECK (same.changes[1].semitones == 0);

    // Far apart, both move halfway.
    const auto far = planMashup ({ { 100, key ("C") }, { 100, key ("F#") } });
    CHECK (std::abs (far.changes[0].semitones) == 3);
    CHECK (std::abs (far.changes[1].semitones) == 3);

    // What the song has already stays.
    const auto fixed = planMashup ({ { 100, key ("Dm") }, { 0, {} } }, 90, key ("Am"));
    CHECK (fixed.tempo == 90);
    CHECK (fixed.changes[0].speed == Approx (0.9));
    CHECK (fixed.changes[0].semitones == semitonesToFit (key ("Dm"), key ("Am")));
    CHECK (fixed.changes[1].speed == 1);
}

TEST_CASE_METHOD (Fixture, "songs are put together in time and in one key", "[mashup]")
{
    const auto one = write ({ .tempo = 104, .root = 9, .isMinor = true, .lead = 0.4, .bars = 24, .seed = 3 }, "one.wav");
    const auto beatsOfOne = beats;
    const auto two = write ({ .tempo = 98, .root = 11, .isMinor = true, .lead = 0.21, .bars = 20, .seed = 8 }, "two.wav");
    const auto beatsOfTwo = beats;
    const auto outcome = run ("mashup.make(['" + one + "', '" + two + "'])");
    std::string notices;
    for (auto& n : outcome.notices) notices += n + "\n";
    INFO (notices);
    CHECK (contains (notices, "104bpm, Am"));
    CHECK (contains (notices, "'one': as it is"));
    CHECK (contains (notices, "6.1% faster, 2 semitones down"));

    CHECK (valueOf ("song.key") == "Am");
    for (int b = 0; b < 18; ++b)
    {
        CHECK (std::abs (heardAt (1, 1 + b) - beatsOfOne[(std::size_t) b * 4]) < 0.015);
        CHECK (std::abs (heardAt (2, 1 + b) - beatsOfTwo[(std::size_t) b * 4]) < 0.015);
    }

    // One step in the history.
    const auto before = session.revision();
    REQUIRE (session.undo());
    CHECK (clips::all (session.project()).empty());
    CHECK (session.revision() == before + 1);
}

TEST_CASE_METHOD (Fixture, "a mix can be looked at before it is made", "[mashup]")
{
    const auto one = write ({ .tempo = 104, .bars = 12, .seed = 3 }, "one.wav"), two = write ({ .tempo = 98, .bars = 12, .seed = 8 }, "two.wav");
    const auto before = state();
    const auto outcome = run ("mashup.make(['" + one + "', '" + two + "'])", { .mode = commands::Session::Mode::check });
    CHECK (outcome.notices.size() == 3);
    CHECK (state() == before);
    CHECK (contains (errorFrom ("mashup.make(['" + one + "'])"), "two files"));
}

TEST_CASE_METHOD (Fixture, "songs follow each other with a handover on the bar", "[mashup]")
{
    const auto one = write ({ .tempo = 120, .root = 9, .isMinor = true, .bars = 24, .seed = 3 }, "one.wav");
    const auto two = write ({ .tempo = 116, .root = 9, .isMinor = true, .bars = 24, .seed = 8 }, "two.wav");
    run ("mashup.make(['" + one + "', '" + two + "', '" + one + "'], order=after, over=4bar)");

    const auto a = clips::find (session.project(), 1), b = clips::find (session.project(), 2), c = clips::find (session.project(), 3);
    CHECK (b.start % bar == 0);
    CHECK (a.end() - b.start <= 4 * bar);
    CHECK (a.end() - b.start > 3 * bar);
    CHECK (b.end() > c.start);

    // Halfway both are up, and at the end only the second.
    const int from = (int) (b.start / bar) + 1;
    const auto curves = get ("t1.automation") + "\n" + get ("t2.automation");
    INFO (curves);
    CHECK (contains (curves, ("t2.vol " + std::to_string (from) + "=-60dB " + std::to_string (from + 2) + "=0dB " + std::to_string (from + 4) + "=0dB").c_str()));
    CHECK (contains (curves, ("t1.vol " + std::to_string (from) + "=0dB " + std::to_string (from + 2) + "=0dB " + std::to_string (from + 4) + "=-60dB").c_str()));
    CHECK (contains (curves, ("d1.b1.gain " + std::to_string (from) + "=0dB").c_str()));
    CHECK (contains (curves, ("d2.b1.gain " + std::to_string (from) + "=-24dB").c_str()));

    // The second song's own handover uses the same equalizer.
    CHECK (session.project().devicesOn ({ Kind::track, 2 }).size() == 1);
}

TEST_CASE_METHOD (Fixture, "a handover that can't be is refused", "[mashup]")
{
    const auto one = write ({ .tempo = 120, .bars = 8, .seed = 3 }, "one.wav");
    run ("a = track.add('A'); b = track.add('B'); c = audio.add(a, '" + one + "', at=1, fit=on); d = audio.add(b, '" + one + "', at=1, fit=on); e = audio.add(a, '" + one + "', at=20, fit=on)");
    CHECK (contains (errorFrom ("mashup.handOver(c1, c3)"), "needs a track for each"));
    CHECK (contains (errorFrom ("mashup.handOver(c1, c2, at=15)"), "isn't playing"));
    run ("mashup.handOver(c1, c2, at=5, over=2bar, bass=off)");
    CHECK (clips::find (session.project(), 2).start == 4 * bar);
    CHECK (clips::find (session.project(), 1).end() == 6 * bar);
    CHECK (session.project().devicesOn ({ Kind::track, 1 }).empty());
}

TEST_CASE_METHOD (Fixture, "a handover is on the bars of a song whose meter changes", "[mashup]")
{
    const auto one = write ({ .tempo = 120, .bars = 12, .seed = 3 }, "one.wav");
    run ("song.tempo = 120; meter.set(at=2, meter=3/4); a = track.add('A'); b = track.add('B'); c = audio.add(a, '" + one + "', at=1, fit=on); d = audio.add(b, '" + one + "', at=1, fit=on); "
         "c.loop = off; d.loop = off; mashup.handOver(c, d, over=2bar)");
    const auto bars = session.project().bars();
    const auto start = clips::find (session.project(), 2).start, end = clips::find (session.project(), 1).end();
    CHECK (bars.startOf (bars.barAt (start)) == start);
    CHECK (bars.startOf (bars.barAt (end)) == end);
    CHECK (bars.barAt (end) - bars.barAt (start) == 2);
}

TEST_CASE_METHOD (Fixture, "clips without notes leave a song free to take the tempo of a mix", "[mashup]")
{
    const auto one = write ({ .tempo = 104, .bars = 12, .seed = 3 }, "one.wav"), two = write ({ .tempo = 98, .bars = 12, .seed = 8 }, "two.wav");
    run ("song.tempo = 140; k = track.add('Kick'); clip.add(k, at=1, len=1bar)");
    run ("mashup.make(['" + one + "', '" + two + "'])");
    CHECK (std::stod (valueOf ("song.tempo")) < 110);
    REQUIRE (session.undo());
    run ("n = clip.add(t1, at=3, notes='1'); mashup.make(['" + one + "', '" + two + "'])");
    CHECK (valueOf ("song.tempo") == "140bpm");
}
