#include "SessionFixture.h"
#include "ai/AllowedFolders.h"
#include "model/MidiFiles.h"
#include "model/Patterns.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::commands;
using Catch::Approx;

namespace
{
struct Fixture : daw::test::SessionFixture
{
    juce::File folder = juce::File::createTempFile ("midi");

    Fixture()       { folder.createDirectory(); }
    ~Fixture()      { folder.deleteRecursively(); }

    std::string pathFor (const char* name) const    { return folder.getChildFile (name).getFullPathName().toStdString(); }
};
}

TEST_CASE_METHOD (Fixture, "a song comes back from a MIDI file as it was", "[commands][midi]")
{
    run ("song.tempo = 93.37; song.meter = 7/8; k = track.add('Kick'); m = track.add('Melodie \xc3\xa4')\n"
         "clip.add(k, at=1, len=4bar, notes='1v90 2.75:.1v127 3+1/3:.2'); clip.add(m, at=2, notes='C4@1:2 E4@1:2 G4@2.013:.017v3')");
    std::vector<std::vector<patterns::SongNote>> before;
    for (auto* t : te::getAudioTracks (session.project().edit())) before.push_back (patterns::notesOn (*t));

    const auto path = pathFor ("song.mid");
    run ("midi.export('" + path + "')");
    REQUIRE (juce::File (path).existsAsFile());

    Session second (newProject());
    REQUIRE (second.run ("midi.import('" + path + "')", {}));
    auto& edit = second.project().edit();
    CHECK (edit.tempoSequence.getTempo (0)->getBpm() == Approx (93.37).epsilon (1e-9));
    CHECK (edit.tempoSequence.getTimeSig (0)->getStringTimeSig() == "7/8");

    const auto tracks = te::getAudioTracks (edit);
    REQUIRE (tracks.size() == 2);
    CHECK (tracks[1]->getName() == juce::String (juce::CharPointer_UTF8 ("Melodie \xc3\xa4")));

    for (int i = 0; i < 2; ++i)
    {
        const auto after = patterns::notesOn (*tracks[i]);
        const auto& expected = before[(std::size_t) i];
        REQUIRE (after.size() == expected.size());
        for (std::size_t n = 0; n < after.size(); ++n)
        {
            CHECK (after[n].start == expected[n].start);
            CHECK (after[n].end == expected[n].end);
            CHECK (after[n].pitch == expected[n].pitch);
            CHECK (after[n].velocity == expected[n].velocity);
        }
    }

    REQUIRE (second.undo());
    CHECK (second.project().tracks().empty());
}

TEST_CASE_METHOD (Fixture, "MIDI files carry changes of tempo and what was played", "[commands][midi]")
{
    run ("k = track.add('Kick'); clip.add(k, at=1, notes='1 1.25 3'); song.swing = 100; m = track.add('Other')");
    session.project().edit().tempoSequence.insertTempo (te::BeatPosition::fromBeats (8), 90.0, 1.0f);
    run ("midi.export('" + pathFor ("a.mid") + "', played=on); midi.export('" + pathFor ("b") + "', pattern=pat1)");

    const auto played = midifiles::read (juce::File (pathFor ("a.mid")));
    REQUIRE (played);
    CHECK (played->tempos.size() == 2);
    CHECK (played->tempos[1].at == 8 * notation::ticksPerBeat);
    CHECK (played->tempos[1].beatsPerMinute == 90.0);
    CHECK (played->tracks[0].notes[1].start == 960 + 480);

    const auto written = midifiles::read (juce::File (pathFor ("b.mid")));
    REQUIRE (written);
    CHECK (written->tracks[0].notes[1].start == 960);

    // Onto a track of a song that has a tempo of its own, which stays.
    run ("midi.import('" + pathFor ("b.mid") + "', at=3, track=t2)");
    INFO (get ("t2"));
    CHECK (contains (get ("t2"), "c2 3..4 pat2"));
    CHECK (get ("song.tempo") == "song.tempo=120bpm");

    juce::File (pathFor ("no.mid")).replaceWithText ("nothing");
    CHECK (contains (errorFrom ("midi.import('" + pathFor ("no.mid") + "')"), "is not a MIDI file"));
    CHECK (contains (errorFrom ("midi.import('/nowhere/x.mid')"), "there is no file"));
    CHECK (contains (errorFrom ("midi.import('x.mid')"), "whole path"));
}

TEST_CASE_METHOD (Fixture, "agents write MIDI files only where they may", "[commands][midi]")
{
    run ("k = track.add('Kick'); clip.add(k, at=1, notes='1 3')");
    const auto script = "midi.export('" + pathFor ("agent.mid") + "')";
    Session::ScriptOptions options;
    options.author = "agent";
    options.mayUseFile = [] (auto&) { return true; };
    CHECK (contains (errorFrom (script, options), "agents may not write files there"));
    CHECK_FALSE (juce::File (pathFor ("agent.mid")).exists());

    options.mayWriteFile = [this] (auto& file) { return ai::isInAny ({ folder }, file); };
    options.mode = Session::Mode::check;
    run (script, options);
    CHECK_FALSE (juce::File (pathFor ("agent.mid")).exists());
    options.mode = Session::Mode::apply;
    run (script, options);
    CHECK (juce::File (pathFor ("agent.mid")).exists());
    CHECK (contains (errorFrom (script, options), "can't replace files"));
}

TEST_CASE_METHOD (Fixture, "a MIDI file's tempo and meter end where it does", "[commands][midi]")
{
    midifiles::Content content { { { "Keys", {} }, { "Bass", {} } }, { { 0, 90 } }, { { 0, 3, 4 } }, 12 * notation::ticksPerBeat };
    for (auto& track : content.tracks)
        for (int i = 0; i < 12; ++i) { notation::Note n; n.start = i * notation::ticksPerBeat; n.length = notation::ticksPerBeat; track.notes.push_back (n); }
    REQUIRE (midifiles::write (juce::File (pathFor ("part.mid")), content));
    run ("k = track.add('Kick'); clip.add(k, at=1, len=16bar, notes='1')");

    SECTION ("in a steady song")
    {
        run ("midi.import('" + pathFor ("part.mid") + "', at=5, tempo=on)");
        CHECK (get ("tempo") == "tempo: 1=120 5=90 9=120 | meter: 1=4/4 5=3/4 9=4/4");
    }

    SECTION ("inside a glide, which goes on from where it would be")
    {
        run ("tempo.set(at=3, bpm=160, over=8bar)");
        run ("midi.import('" + pathFor ("part.mid") + "', at=5, tempo=on)");
        CHECK (get ("tempo") == "tempo: 1=120 3..5=130 5=90 9=145 9..12=160 | meter: 1=4/4 5=3/4 9=4/4");
    }

    SECTION ("and it says what it made and what it left out")
    {
        const auto notices = run ("midi.import('" + pathFor ("part.mid") + "', at=5)").notices;
        REQUIRE (notices.size() == 2);
        CHECK (notices[0] == "the file's 90bpm 3/4 is left out; tempo=on takes the tempo and meter too");
        CHECK (notices[1] == "t2 \"Keys\" with c2, t3 \"Bass\" with c3; add an instrument to hear them");
        CHECK (get ("tempo") == "tempo: 1=120 | meter: 1=4/4");
    }
}
