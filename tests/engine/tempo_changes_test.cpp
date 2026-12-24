#include "ChangingSong.h"
#include "engine/Export.h"
#include "model/Clips.h"
#include "model/SongTime.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
constexpr auto beat = notation::ticksPerBeat;

struct Fixture : test::ChangingSong
{
    juce::TemporaryFile file { ".wav" };

    /** Clicks at these times. */
    std::string clicks (const std::vector<double>& times, double seconds)
    {
        std::vector<float> audio ((std::size_t) juce::roundToInt (seconds * 44100));
        for (double t : times)
            for (int i = 0; i < 100; ++i) audio[(std::size_t) (juce::roundToInt (t * 44100) + i)] = 0.8f * std::exp (-(float) i / 15.0f) * ((i / 5) % 2 == 0 ? 1.0f : -1.0f);

        test::writeAudio (file.getFile(), audio);
        return file.getFile().getFullPathName().toStdString();
    }

    /** The loudest place near a time, or -1 if it is quiet there. */
    static double clickNear (const juce::AudioBuffer<float>& audio, double seconds)
    {
        const int from = std::max (0, juce::roundToInt ((seconds - 0.08) * 44100)), end = std::min (audio.getNumSamples(), juce::roundToInt ((seconds + 0.08) * 44100));
        int loudest = from;
        for (int i = from; i < end; ++i) if (std::abs (audio.getSample (0, i)) > std::abs (audio.getSample (0, loudest))) loudest = i;
        return from < end && std::abs (audio.getSample (0, loudest)) > 0.1f ? loudest / 44100.0 : -1.0;
    }

    clips::Clip clip (int number)       { return clips::find (session.project(), number); }
};
}

TEST_CASE_METHOD (Fixture, "notes play on time through changes of tempo and meter", "[tempo]")
{
    run ("t = track.add('Keys'); clip.add(t, at=1, len=34, notes='C4: 1 2 3 4')");
    for (int blockSize : { 64, 512, 2048 })
    {
        const auto events = render (session.project(), { .blockSize = blockSize });
        REQUIRE (events.size() == 34);
        double worst = 0;
        for (std::size_t i = 0; i < events.size(); ++i) worst = std::max (worst, std::abs (events[i].seconds - secondsAt ((double) i)));
        INFO ("block " << blockSize << ": " << worst * 1000.0 << " ms");
        CHECK (worst < 0.001);
    }
}

TEST_CASE_METHOD (Fixture, "a loop that follows the song stays on the beat through changes of tempo", "[tempo]")
{
    run ("t = track.add('Loop'); c = audio.add(t, '" + clicks ({ 0, 0.5, 1.0, 1.5 }, 2.0) + "', at=1, tempo=120); c.len = 34");
    CHECK (clip (1).length == 34 * beat);

    for (int blockSize : { 64, 512, 2048 })
    {
        const auto audio = renderAudio (session.project(), { .blockSize = blockSize });
        double worst = 0;
        for (int b = 1; b < 34; ++b)
        {
            const double found = clickNear (audio, secondsAt (b));
            INFO ("beat " << b << " at " << secondsAt (b) << " found " << found);
            CHECK (found >= 0);
            worst = std::max (worst, std::abs (found - secondsAt (b)));
        }
        INFO ("block " << blockSize << ": " << worst * 1000.0 << " ms");
        CHECK (worst < 0.004);
    }
}

TEST_CASE_METHOD (Fixture, "audio that doesn't follow the song plays at its own speed through changes of tempo", "[tempo]")
{
    run ("t = track.add('Voice'); c = audio.add(t, '" + clicks ({ 1, 5, 9, 11 }, 12.0) + "', at=3)");
    const auto audio = renderAudio (session.project());
    for (double t : { 1.0, 5.0, 9.0, 11.0 }) CHECK (clickNear (audio, 4.0 + t) == Approx (4.0 + t).margin (0.0005));
    CHECK (songtime::toTime (session.project().edit(), clip (1).end()).inSeconds() == Approx (16.0).margin (0.001));

    // Cut and moved, each part still plays what it did.
    run ("clip.split(c1, at=6)");
    const auto split = renderAudio (session.project());
    for (double t : { 1.0, 5.0, 9.0, 11.0 }) CHECK (clickNear (split, 4.0 + t) == Approx (4.0 + t).margin (0.0005));

    const double seventh = secondsAt (28), sixth = secondsAt (19);
    run ("clip.delete(c1); clip.move(c2, to=9)");
    const auto moved = renderAudio (session.project());
    for (double t : { 9.0, 11.0 }) CHECK (clickNear (moved, seventh + 4.0 + t - sixth) == Approx (seventh + 4.0 + t - sixth).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "an export of some bars has their length and their beats", "[tempo][export]")
{
    run ("t = track.add('Loop'); c = audio.add(t, '" + clicks ({ 0, 0.5, 1.0, 1.5 }, 2.0) + "', at=1, tempo=120); c.len = 34");
    const auto bars = session.project().bars();
    juce::TemporaryFile target (".wav");
    ExportOptions options;
    options.file = target.getFile();
    options.sampleRate = 44100;
    options.range = std::pair { bars.startOf (6), bars.startOf (10) };
    options.ending = ExportOptions::Ending::cut;
    const auto job = Export::create (session.project(), options);
    REQUIRE (job);
    REQUIRE ((*job)->renderNow());

    juce::WavAudioFormat wav;
    const std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (options.file.createInputStream().release(), true));
    juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&audio, 0, audio.getNumSamples(), 0, true, true);
    const double start = secondsAt (19), end = secondsAt (31);
    CHECK (audio.getNumSamples() / 44100.0 == Approx (end - start).margin (0.001));
    for (int b = 20; b < 31; ++b) CHECK (clickNear (audio, secondsAt (b) - start) == Approx (secondsAt (b) - start).margin (0.004));
}

TEST_CASE_METHOD (Fixture, "clips keep their beats and their sound when the tempo changes around them", "[tempo]")
{
    const auto path = clicks ({ 0, 0.5, 1.0, 1.5 }, 2.0);
    run ("t = track.add('Loop'); clip.add(t, at=9.2, len=5, notes='1 3'); audio.add(t, '" + path + "', at=6, tempo=120); u = track.add('Raw'); r = audio.add(u, '" + path + "', at=9); r.speed = 50%");
    run ("clip.trim(c1, start=9.3); clip.trim(c2, start=6.2)");
    run ("automation.set(t1.vol, '1=0dB 7=-6dB 11=0dB')");
    const auto state = [&] { return get ("c1") + get ("c2") + get ("t1.vol.automation"); };
    const auto before = state();

    run ("tempo.clear(); song.tempo = 97; tempo.set(at=3.2, bpm=133.3); tempo.set(at=7, bpm=60, over=3)");
    CHECK (state() == before);
    const auto start = clip (3).start;
    CHECK (start == 28 * beat);
    CHECK (songtime::toTime (session.project().edit(), clip (3).end()).inSeconds() - songtime::toTime (session.project().edit(), start).inSeconds() == Approx (4.0).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "tempo and meter changes are read, removed and undone", "[tempo]")
{
    CHECK (get ("tempo") == "tempo: 1=120 5..7=180 9=90 | meter: 1=4/4 5=3/4");
    CHECK (contains (get ("song"), "\ntempo: 1=120 5..7=180 9=90 | meter: 1=4/4 5=3/4"));
    CHECK (get ("song.tempo") == "song.tempo=120bpm");

    run ("tempo.clear(bars=7)");
    CHECK (contains (get ("tempo"), "tempo: 1=120 9=90 |"));
    REQUIRE (session.undo());
    CHECK (contains (get ("tempo"), "tempo: 1=120 5..7=180 9=90 |"));
    run ("tempo.clear(); meter.clear()");
    CHECK (get ("tempo") == "tempo: 1=120 | meter: 1=4/4");
    CHECK_FALSE (contains (get ("song"), "tempo:"));
    CHECK (contains (errorFrom ("meter.set(at=3.2, meter='3/4')"), "starts with a bar"));
    CHECK (contains (errorFrom ("meter.set(at=3, meter='3/5')"), "is not a time signature"));
}

TEST_CASE_METHOD (Fixture, "lengths in bars, notes and sections follow the meter where they are", "[tempo]")
{
    run ("t = track.add('Kick'); clip.add(t, at=5, len=2bar, notes='1 3 | 2'); clip.add(t, at=4, len=2bar, notes='1 4')");
    CHECK (clip (1).length == 6 * beat);
    CHECK (contains (get ("pat1.notes"), "1 3 | 2"));
    CHECK (clip (2).length == 7 * beat);
    CHECK (contains (errorFrom ("clip.add(t1, at=5, notes='4')"), "3"));

    run ("section.add('Verse', at=1); section.add('Waltz', at=5)");
    CHECK (contains (get ("sections"), "\"Waltz\" 5..7"));
}

TEST_CASE_METHOD (Fixture, "a section takes its tempo and meter along", "[tempo]")
{
    run ("t = track.add('Kick'); clip.add(t, at=5, len=2bar, notes='1 3'); section.add('Verse', at=1); section.add('Waltz', at=5); section.add('End', at=9)");
    run ("section.move(s2, to=1)");
    CHECK (contains (get ("sections"), "\"Waltz\" 1..5, s1 \"Verse\" 5..9"));
    CHECK (contains (get ("tempo"), "meter: 1=3/4 5=4/4 9=3/4"));
    CHECK (contains (get ("tempo"), "tempo: 1=120 1..3=180 5=120 9=90"));
    REQUIRE (session.undo());
    CHECK (get ("tempo") == "tempo: 1=120 5..7=180 9=90 | meter: 1=4/4 5=3/4");

    run ("time.delete(bars=1..5)");
    CHECK (get ("tempo") == "tempo: 1=120 1..3=180 5=90 | meter: 1=3/4");
    REQUIRE (session.undo());
    run ("time.insert(at=5, len=2bar)");
    CHECK (get ("tempo") == "tempo: 1=120 7..9=180 11=90 | meter: 1=4/4 7=3/4");
}

TEST_CASE_METHOD (test::SessionFixture, "a beat is a quarter note in any meter", "[tempo]")
{
    run ("song.tempo = 120; t = track.add('Keys'); clip.add(t, at=1, len=8, notes='C4: 1 2 3 4')");
    const auto before = render (session.project());
    run ("song.meter = '6/8'");
    const auto after = render (session.project());
    REQUIRE (after.size() == before.size());
    for (std::size_t i = 0; i < before.size(); ++i) CHECK (after[i].seconds == Approx (before[i].seconds).margin (0.0001));
    CHECK (session.project().ticksPerBar() == 3 * beat);
    CHECK (session.project().toTicks ({ 3 }) == 6 * beat);
}

TEST_CASE ("bars are counted through changes of meter", "[tempo]")
{
    using notation::BarMap;
    const BarMap bars ({ { 1, { 4, 4 } }, { 3, { 7, 8 } }, { 5, { 3, 4 } } });
    CHECK (bars.startOf (3) == 8 * beat);
    CHECK (bars.startOf (4) == 8 * beat + 7 * beat / 2);
    CHECK (bars.startOf (6) == 18 * beat);
    CHECK (bars.barAt (8 * beat - 1) == 2);
    CHECK (bars.barAt (-1) == 0);
    for (notation::Ticks t : { 0 * beat, 5 * beat, 12 * beat, 17 * beat + 7 }) CHECK (bars.toTicks (bars.toPosition (t)) == t);

    const auto bar = 4 * beat;
    CHECK (bars.snap (10 * beat, bar) == 11 * beat + beat / 2);
    CHECK (bars.snapDown (17 * beat, bar) == 15 * beat);
    CHECK (bars.next (4 * beat, 2 * bar) == 8 * beat);
    CHECK (bars.snap (12 * beat - 1, beat) == 11 * beat + beat / 2);        // beats start again with each bar
    CHECK (bars.next (11 * beat, beat) == 11 * beat + beat / 2);
}

TEST_CASE_METHOD (test::SessionFixture, "a new tempo inside a glide leaves the way up to it alone", "[tempo]")
{
    const auto tempoAt = [&] (int bar) { return songtime::tempoAt (session.project().edit(), session.project().toTicks ({ bar })); };
    run ("song.tempo = 100; tempo.set(at=5, bpm=90, over=4bar)");
    const auto sixth = songtime::toTime (session.project().edit(), 20 * beat).inSeconds();
    run ("tempo.set(at=7, bpm=140)");
    CHECK (contains (get ("tempo"), "tempo: 1=100 5..7=95 7=140 9=90 |"));
    CHECK (tempoAt (6) == Approx (97.5).margin (0.01));
    CHECK (songtime::toTime (session.project().edit(), 20 * beat).inSeconds() == Approx (sixth).margin (0.005));       // a glide is played in steps, which fall a little differently now

    run ("tempo.clear(at=7)");
    CHECK (contains (get ("tempo"), "tempo: 1=100 5..7=95 9=90 |"));

    // Where a glide arrives, the tempo is what it goes to.
    run ("tempo.clear(); tempo.set(at=5, bpm=90, over=4bar); tempo.set(at=9, bpm=80)");
    CHECK (contains (get ("tempo"), "tempo: 1=100 5..9=80 |"));
}

TEST_CASE_METHOD (test::SessionFixture, "a glide says which tempo changes it replaces", "[tempo]")
{
    run ("song.tempo = 100; tempo.set(at=9, bpm=140); tempo.set(at=17, bpm=90)");
    CHECK (run ("tempo.set(at=5, bpm=120, over=20bar)").notices == std::vector<std::string> { "removed the tempo changes at 9 and 17" });
    CHECK (run ("tempo.set(at=30, bpm=100)").notices.empty());
}
