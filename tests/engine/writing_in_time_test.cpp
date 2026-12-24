#include "ChangingSong.h"
#include "model/MidiFiles.h"
#include "model/MusicalKey.h"
#include "model/Patterns.h"
#include "model/SongTime.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
constexpr auto beat = notation::ticksPerBeat;

/** Swing, note effects and MIDI files in a song that changes its tempo and meter. */
struct Fixture : test::ChangingSong
{
    juce::File folder = juce::File::createTempFile ("writing");

    Fixture()       { folder.createDirectory(); }
    ~Fixture()      { folder.deleteRecursively(); }

    std::string pathFor (const char* name) const    { return folder.getChildFile (name).getFullPathName().toStdString(); }

    /** The furthest that a note is from where it should be, in milliseconds. */
    double worst (const std::vector<double>& beats, const test::RenderSettings& settings = {})
    {
        const auto events = render (session.project(), settings);
        REQUIRE (events.size() == beats.size());
        double most = 0;
        for (std::size_t i = 0; i < beats.size(); ++i) most = std::max (most, std::abs (events[i].seconds - secondsAt (beats[i])) * 1000);
        return most;
    }

    std::vector<double> startsOf (const Project& project, const test::RenderSettings& settings = {})
    {
        std::vector<double> starts;
        for (auto& e : render (project, settings)) starts.push_back (e.seconds);
        return starts;
    }

    /** The beat at which each note of the first track plays. */
    std::vector<double> playedBeats()
    {
        std::vector<double> beats;
        for (auto& n : patterns::notesOn (*te::getAudioTracks (session.project().edit())[0])) beats.push_back (notation::toBeats (n.start));
        return beats;
    }

    /** Puts the probe behind the note effects that are added later. */
    void addProbe()
    {
        auto& edit = session.project().edit();
        te::getAudioTracks (edit)[0]->pluginList.insertPlugin (edit.getPluginCache().createNewPlugin (test::NoteProbe::xmlTypeName, {}), 0, nullptr);
    }
};

void checkSame (const std::vector<double>& a, const std::vector<double>& b, double tolerance)
{
    REQUIRE (a.size() == b.size());
    double most = 0;
    for (std::size_t i = 0; i < a.size(); ++i) most = std::max (most, std::abs (a[i] - b[i]));
    INFO ("furthest apart: " << most * 1000 << " ms");
    CHECK (most < tolerance);
}
}

TEST_CASE_METHOD (Fixture, "swing keeps its place in the beat through changes of tempo", "[tempo][swing]")
{
    run ("t = track.add('Hat'); clip.add(t, at=1, len=34, notes='1..4.75/.25'); song.swing = 50");
    std::vector<double> beats;
    for (int i = 0; i < 34 * 4; ++i) beats.push_back (i * 0.25 + (i % 2 != 0 ? 0.0625 : 0.0));

    for (int size : { 64, 512, 2048 })
    {
        const double most = worst (beats, { .blockSize = size });
        INFO ("block " << size << ": " << most << " ms");
        CHECK (most < 0.5);
    }
}

TEST_CASE_METHOD (Fixture, "swing and grooves start again with the bar in every meter", "[tempo][swing]")
{
    // Seven eighths: without a new start the second bar would swing the other way round.
    run ("meter.clear(); song.meter = '7/8'; song.swingStep = 1/8; song.swing = 100; t = track.add('Hat'); clip.add(t, at=1, len=2bar, notes='1..4/.5 | 1..4/.5')");
    std::vector<double> expected;
    for (int bar : { 0, 1 })
        for (int i = 0; i < 7; ++i) expected.push_back (bar * 3.5 + i * 0.5 + (i % 2 != 0 ? 0.25 : 0.0));
    CHECK (playedBeats() == expected);

    // The same clip in 4/4 needs no bars to be right.
    run ("song.meter = '4/4'");
    CHECK (playedBeats()[7] == 3.75);
    CHECK (playedBeats()[8] == 4.0);
}

TEST_CASE_METHOD (Fixture, "a groove from a bar of 4/4 fits the bars of a waltz", "[tempo][swing]")
{
    // The first beat is late, and nothing else.
    run ("t = track.add('Hat'); clip.add(t, at=1, notes='1.05 2 3 4'); clip.add(t, at=5, len=2bar, notes='1 2 3 | 1 2 3')");
    run ("groove.take(pat1, to=pat2)");
    CHECK (get ("pat2.groove").find ("\"20 0 0 0 ") != std::string::npos);
    const auto beats = playedBeats();
    REQUIRE (beats.size() == 10);
    for (int i = 0; i < 6; ++i) CHECK (beats[(std::size_t) i + 4] == Approx (16 + i + (i % 3 == 0 ? 0.05 : 0.0)));

    // And one that was taken from a waltz has the length of its bar.
    run ("groove.take(pat2)");
    CHECK (get ("song.groove") == "song.groove=\"0 0 0 0 0 0 0 0 0 0 0 0\"");
}

TEST_CASE_METHOD (Fixture, "an arpeggiator stays on the grid through changes of tempo and meter", "[tempo][noteeffect]")
{
    run ("t = track.add('Keys'); clip.add(t, at=1, len=34, notes='[C4 E4 G4]@1:4')");
    addProbe();
    run ("a = device.add(t1, 'arp')");
    std::vector<double> beats;
    for (int i = 0; i < 34 * 4; ++i) beats.push_back (i * 0.25);

    for (int size : { 64, 512, 2048 })
    {
        const double most = worst (beats, { .blockSize = size });
        INFO ("block " << size << ": " << most << " ms");
        CHECK (most < 1.0);
    }

    // With swing in the device, and in blocks that start anywhere.
    run ("d1.swing = 50%");
    for (int i = 1; i < 34 * 4; i += 2) beats[(std::size_t) i] += 0.0625;
    const double most = worst (beats, { .blockSize = 441 });
    INFO (most << " ms");
    CHECK (most < 1.0);
}

TEST_CASE_METHOD (Fixture, "a free arpeggiator keeps its own speed while the tempo changes", "[tempo][noteeffect]")
{
    run ("t = track.add('Keys'); p = pattern.add(t, len=22, notes='[C4 E4 G4]@1:22'); clip.place(p, at=4)");
    addProbe();
    run ("a = device.add(t1, 'arp'); a.free = on; a.speed = 7.3Hz");

    for (int size : { 64, 2048 })
    {
        const auto starts = startsOf (session.project(), { .blockSize = size });
        REQUIRE (starts.size() > 60);
        double most = 0;
        for (std::size_t i = 0; i < starts.size(); ++i) most = std::max (most, std::abs (starts[i] - secondsAt (12) - (double) i / 7.3));
        INFO ("block " << size << ": " << most * 1000 << " ms");
        CHECK (most < 0.001);
    }
}

TEST_CASE_METHOD (Fixture, "notes of a free arpeggiator are written at the tempo where the pattern plays", "[tempo][noteeffect]")
{
    run ("t = track.add('Keys'); clip.add(t, at=9, len=2bar, notes='[C4 E4 G4]@1:3 | [C4 F4]@1:2')");
    addProbe();
    run ("a = device.add(t1, 'arp'); a.free = on; a.speed = 7.3Hz; song.swing = 40; t1.swing = 50%");
    const auto before = startsOf (session.project());
    REQUIRE (before.size() > 20);
    run ("device.printNotes(d1)");
    checkSame (startsOf (session.project()), before, 0.002);
}

TEST_CASE_METHOD (Fixture, "a song with changes of tempo and meter comes back from a MIDI file", "[tempo][midi]")
{
    run ("t = track.add('Keys'); clip.add(t, at=1, len=34, notes='C4: 1 2.25 3 4.5'); u = track.add('Hat'); clip.add(u, at=6, len=5bar, notes='1 2.75 3'); song.swing = 60");
    const auto before = startsOf (session.project());
    run ("midi.export('" + pathFor ("song.mid") + "', played=on)");

    // Another program only knows tempos that stay until the next one.
    const auto content = midifiles::read (juce::File (pathFor ("song.mid")));
    REQUIRE (content);
    const auto secondsInFile = [&] (notation::Ticks at)
    {
        double seconds = 0;
        for (std::size_t i = 0; i < content->tempos.size(); ++i)
        {
            const auto& tempo = content->tempos[i];
            const auto end = i + 1 < content->tempos.size() ? std::min (at, content->tempos[i + 1].at) : at;
            if (end > tempo.at) seconds += notation::toBeats (end - tempo.at) * 60.0 / tempo.beatsPerMinute;
        }
        return seconds;
    };
    for (int b = 0; b <= 40; ++b) CHECK (secondsInFile (b * beat) == Approx (secondsAt (b)).margin (0.0002));
    REQUIRE (content->meters.size() == 2);
    CHECK (content->meters[1].at == 16 * beat);

    commands::Session second (newProject());
    REQUIRE (second.run ("midi.import('" + pathFor ("song.mid") + "')", {}));
    CHECK (second.project().bars().changes() == session.project().bars().changes());
    checkSame (startsOf (second.project()), before, 0.001);
    REQUIRE (second.undo());
    CHECK (songtime::hasOneTempo (second.project().edit()));
    CHECK (second.project().bars().changes().size() == 1);
}

TEST_CASE_METHOD (Fixture, "a pattern's MIDI file has the tempo and meter of its place", "[tempo][midi]")
{
    run ("t = track.add('Keys'); clip.add(t, at=9, len=2bar, notes='1 3 | 2')");
    run ("midi.export('" + pathFor ("late.mid") + "', pattern=pat1); clip.place(pat1, at=2)");
    run ("midi.export('" + pathFor ("clip.mid") + "', pattern=c1)");

    for (auto* name : { "late.mid", "clip.mid" })
    {
        const auto content = midifiles::read (juce::File (pathFor (name)));
        REQUIRE (content);
        REQUIRE (content->tempos.size() == 1);
        CHECK (content->tempos[0].beatsPerMinute == 90);
        CHECK (content->meters[0].top == 3);
    }
}

TEST_CASE_METHOD (Fixture, "a MIDI file brings its tempo and meter to where it is put", "[tempo][midi]")
{
    // A bar of 4/4 at 100, then 7/8 at 140.
    midifiles::Content content { { { "Keys", {} } }, { { 0, 100 }, { 4 * beat, 140 } }, { { 0, 4, 4 }, { 4 * beat, 7, 8 } }, 11 * beat };
    for (int i = 0; i < 11; ++i) { notation::Note n; n.start = i * beat; n.length = beat / 2; content.tracks[0].notes.push_back (n); }
    REQUIRE (midifiles::write (juce::File (pathFor ("part.mid")), content));
    const auto import = "midi.import('" + pathFor ("part.mid") + "', at=";

    SECTION ("into an empty song, which takes them from its start")
    {
        run ("tempo.clear(); meter.clear(); song.meter = '3/4'; " + import + "3)");
        CHECK (get ("tempo") == "tempo: 1=100 4=140 | meter: 1=4/4 4=7/8");
        CHECK (contains (get ("t1"), "c1 3..6"));           // whole bars, though they differ in length
    }

    SECTION ("into the middle of a song, when asked")
    {
        run ("k = track.add('Kick'); clip.add(k, at=1, notes='1'); " + import + "3, tempo=on)");
        CHECK (contains (get ("tempo"), "tempo: 1=120 3=100 4=140 "));
        CHECK (contains (get ("tempo"), "meter: 1=4/4 4=7/8"));
        CHECK (contains (get ("tempo"), "=90 |"));
    }

    SECTION ("and leaves them alone otherwise")
    {
        run ("k = track.add('Kick'); clip.add(k, at=1, notes='1')");
        const auto before = get ("tempo");
        run (import + "5)");
        CHECK (get ("tempo") == before);
        CHECK (contains (get ("t2"), "c2 5..9"));           // eleven beats are four bars of a waltz
    }
}

TEST_CASE_METHOD (Fixture, "loops fit a song in a mode by the notes they share", "[tempo][writing]")
{
    const auto key = [] (const char* text) { return *MusicalKey::parse (text); };
    CHECK (semitonesToFit (key ("C"), key ("D dorian")) == 0);
    CHECK (semitonesToFit (key ("Am"), key ("D dorian")) == 0);
    CHECK (semitonesToFit (key ("G mixolydian"), key ("C")) == 0);
    CHECK (semitonesToFit (key ("Dm"), key ("D dorian")) == -5);
    CHECK (semitonesToFit (key ("C"), key ("Am")) == 0);
    CHECK (semitonesToFit (key ("C"), key ("A harmonic minor")) == 0);
    CHECK (semitonesToFit (key ("C"), key ("D")) == 2);
}
