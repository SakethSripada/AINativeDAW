#include "recording/Studio.h"

using namespace daw;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using test::beat, test::bar;

namespace
{
struct Player : test::Studio
{
    Player()
    {
        auto* keys = te::getAudioTracks (session.project().edit())[0];
        keys->pluginList.insertPlugin (session.project().edit().getPluginCache().createNewPlugin (test::NoteProbe::xmlTypeName, {}), 0, nullptr);
        test::NoteProbe::events.clear();
    }

    /** As the interface does after every step. */
    void edit (const std::string& script)
    {
        run (script);
        transport.refreshLoop();
        settle();
    }

    /** Plays on and returns the bars that the playhead was in, each time that it changed. */
    std::vector<int> barsPlayed (double seconds)
    {
        std::vector<int> list;

        for (double t = 0; t < seconds; t += 0.05)
        {
            play (0.05);
            const int now = session.project().bars().barAt (transport.position());
            if (list.empty() || list.back() != now) list.push_back (now);
        }

        return list;
    }

    double positionInBeats() const              { return beats (transport.position()); }
    static std::size_t notesHeard()             { return test::NoteProbe::events.size(); }
};
}

TEST_CASE_METHOD (Player, "an empty song goes around eight bars, and what is placed meanwhile is heard in the next round", "[engine][transport][loop]")
{
    CHECK (transport.isLooping());
    CHECK (transport.loopMode() == LoopMode::song);
    CHECK (transport.loopRange() == Transport::Range { 0, 8 * bar });

    transport.play();
    play (5.0);
    CHECK (positionInBeats() == Approx (10).margin (0.2));
    edit ("clip.add(Keys, at=1, len=8bar, notes='C4@1')");      // for a place that has passed
    play (10.0);
    CHECK (positionInBeats() == Approx (30).margin (0.2));
    const auto before = notesHeard();
    play (2.0);
    CHECK (notesHeard() == before + 1);
    CHECK (positionInBeats() == Approx (2).margin (0.2));
}

TEST_CASE_METHOD (Player, "the loop grows and shrinks with the song and never moves the playhead in a round", "[engine][transport][loop]")
{
    edit ("clip.add(Keys, at=1, len=2bar, notes='C4@1')");
    CHECK (transport.loopRange() == Transport::Range { 0, 2 * bar });
    transport.play();
    play (1.0);
    edit ("clip.add(Keys, at=4, len=1bar, notes='C4@1')");
    CHECK (barsPlayed (8.0) == std::vector { 1, 2, 3, 4, 1 });

    play (6.0);                                                 // in the fourth bar
    CHECK (positionInBeats() == Approx (14).margin (0.3));
    edit ("clip.delete(c2)");
    CHECK (barsPlayed (6.0) == std::vector { 4, 1, 2, 1 });
}

TEST_CASE_METHOD (Player, "another clip is only looped once the round has ended", "[engine][transport][loop]")
{
    edit ("p = pattern.add(Keys, notes='C4@1'); clip.place(p, at=1, len=2bar); q = pattern.add(Keys, notes='E4@1'); clip.place(q, at=5, len=4bar)");
    transport.setPosition (4 * beat);
    transport.setLoopedClip (1);
    CHECK (transport.loopRange() == Transport::Range { bar, 2 * bar });     // the pass at the playhead
    transport.play();
    play (3.0);
    test::NoteProbe::events.clear();
    transport.setLoopedClip (2, Transport::When::afterRound);
    CHECK (transport.loopRange() == Transport::Range { 4 * bar, 5 * bar });
    CHECK (barsPlayed (5.0) == std::vector { 2, 5 });

    // Exactly at the bar line: the first note comes with the jump.
    const auto& events = test::NoteProbe::events;
    REQUIRE (events.size() >= 2);
    CHECK (std::ranges::count_if (events, [] (auto& e) { return e.pitch == 64; }) >= 2);
    CHECK (std::ranges::count_if (events, [] (auto& e) { return e.pitch == 60 && e.seconds > 7; }) == 0);

    // Its clip goes: the whole song is what is left.
    edit ("clip.delete(c2)");
    CHECK (transport.loopRange() == Transport::Range { 0, 2 * bar });
    CHECK (transport.loopMode() == LoopMode::song);
    REQUIRE (session.undo());
    CHECK (transport.loopMode() == LoopMode::clip);
}

TEST_CASE_METHOD (Player, "with the loop off playback ends with the song and goes back", "[engine][transport][loop]")
{
    edit ("clip.add(Keys, at=1, len=2bar, notes='C4@1')");
    transport.setLooping (false);
    transport.setPosition (4 * beat);
    transport.play();
    play (1.9);
    CHECK (transport.isPlaying());
    play (1.0);
    CHECK_FALSE (transport.isPlaying());
    CHECK (positionInBeats() == Approx (4).margin (0.01));

    transport.setStaysWhereStopped (true);
    transport.play();
    play (3.0);
    CHECK_FALSE (transport.isPlaying());
    CHECK (positionInBeats() > 8);

    // From behind the end it plays on.
    transport.setPosition (12 * beat);
    transport.play();
    play (4.0);
    CHECK (transport.isPlaying());
    transport.togglePlay();
    CHECK (positionInBeats() == Approx (20).margin (0.3));
}

TEST_CASE_METHOD (Player, "an echo fades before playback ends", "[engine][transport][loop]")
{
    edit ("device.add(Keys, 'wavetable'); device.add(Keys, 'delay'); clip.add(Keys, at=1, len=2bar, notes='C4@2:4')");
    transport.setLooping (false);
    transport.setPosition (4 * beat);
    transport.play();
    play (2.5);
    CHECK (transport.isPlaying());
    play (32.0);
    CHECK_FALSE (transport.isPlaying());
}

TEST_CASE_METHOD (Player, "bars that an agent borrows give the user's loop back when playback stops", "[engine][transport][loop]")
{
    edit ("clip.add(Keys, at=1, len=8bar, notes='C4@1')");
    transport.setLoopRange ({ 2 * bar, 4 * bar });
    transport.setLooping (false);
    transport.borrowLoop (Transport::Range { 0, bar });
    transport.setPosition (0);
    transport.play();
    CHECK (transport.isLooping());
    CHECK (transport.loopRange() == Transport::Range { 0, bar });
    CHECK (barsPlayed (3.0) == std::vector { 1 });
    transport.stop();
    CHECK_FALSE (transport.isLooping());
    CHECK (transport.loopRange() == Transport::Range { 2 * bar, 4 * bar });
}

TEST_CASE_METHOD (Player, "what is looped is saved, follows the tempo and isn't undone", "[engine][transport][loop]")
{
    run ("clip.add(Keys, at=5, len=4bar, notes='C4@1')");
    transport.setLoopedClip (1);
    REQUIRE (session.undo());
    REQUIRE (session.redo());
    CHECK (transport.loopMode() == LoopMode::clip);

    edit ("song.tempo = 60");
    CHECK (transport.loopRange() == Transport::Range { 4 * bar, 5 * bar });
    CHECK (session.project().edit().getTransport().getLoopRange().getStart().inSeconds() == Approx (16.0));
    CHECK_THAT (*commands::read (session, "song"), ContainsSubstring (" loop=c1"));

    const juce::TemporaryFile file (".daw");
    REQUIRE (projectfile::save (session.project(), file.getFile()));
    const auto opened = projectfile::open (*engine, file.getFile());
    REQUIRE (opened);
    const Transport again (**opened);
    CHECK (again.loopMode() == LoopMode::clip);
    CHECK (again.isLooping());
    CHECK (again.loopRange() == Transport::Range { 4 * bar, 5 * bar });
}

TEST_CASE_METHOD (test::EngineFixture, "a project from before there were loop modes keeps its loop", "[engine][transport][loop]")
{
    for (const bool wasOn : { true, false })
    {
        const auto project = newProject();
        auto header = project->edit().state.getChildWithName (ids::project);
        for (auto& id : { ids::loopOn, ids::loopMode, ids::loopStart, ids::loopEnd, ids::loopClip, ids::loopAt }) header.removeProperty (id, nullptr);
        auto& engineTransport = project->edit().getTransport();
        engineTransport.setLoopRange ({ te::TimePosition::fromSeconds (2.0), te::TimePosition::fromSeconds (6.0) });
        engineTransport.looping = wasOn;

        const Transport transport (*project);
        CHECK (transport.loopMode() == LoopMode::range);
        CHECK (transport.isLooping() == wasOn);
        CHECK (transport.loopRange() == Transport::Range { bar, 3 * bar });
    }
}

TEST_CASE_METHOD (Player, "a minute of playback changes nothing", "[engine][transport][loop]")
{
    edit ("clip.add(Keys, at=1, len=2bar, notes='C4@1')");
    transport.setPosition (bar);
    const auto revision = session.revision();
    const juce::TemporaryFile before (".daw"), after (".daw");
    REQUIRE (projectfile::save (session.project(), before.getFile()));
    transport.play();
    play (59.5);
    transport.togglePlay();
    REQUIRE (projectfile::save (session.project(), after.getFile()));

    CHECK (session.revision() == revision);
    CHECK (transport.position() == bar);
    const auto now = juce::StringArray::fromLines (after.getFile().loadFileAsString()), then = juce::StringArray::fromLines (before.getFile().loadFileAsString());
    REQUIRE (now.size() == then.size());
    for (int i = 0; i < now.size(); ++i) CHECK (now[i] == then[i]);
    CHECK (notesHeard() == 30);
}

TEST_CASE_METHOD (Player, "a jump is told, and a note that is held sounds until it is let go", "[engine][transport]")
{
    std::vector<notation::Ticks> jumps;
    transport.onJump = [&] (notation::Ticks t) { jumps.push_back (t); };
    transport.setPosition (bar);
    transport.play();
    play (1.0);
    transport.togglePlay();
    CHECK (jumps == std::vector<notation::Ticks> { bar, bar });
    transport.onJump = nullptr;

    edit ("device.add(Vox, 'wavetable')");
    const auto loudnessAfter = [&] (double seconds)
    {
        play (seconds);
        juce::AudioBuffer<float> audio (2, blockSize);
        juce::MidiBuffer midi;
        audio.clear();
        card.processBlock (audio, midi);
        return audio.getMagnitude (0, blockSize);
    };

    transport.audition (2, 60, 100, Transport::Audition::held);
    CHECK (loudnessAfter (1.5) > 0.005f);
    transport.endAudition();
    CHECK (loudnessAfter (3.0) < 0.001f);
}

TEST_CASE_METHOD (Player, "tracks keep the names they were given when others come and go", "[engine][names]")
{
    run ("track.add('Track 7'); a = track.add('Track 1'); track.delete(Keys)");
    session.project().edit().getTransport().ensureContextAllocated();
    CHECK (session.project().nameOf ({ Kind::track, 3 }) == "Track 7");
    CHECK (session.project().nameOf ({ Kind::track, 4 }) == "Track 1");
    run ("track.group('Folder 9', ['Track 7'])");
    run ("track.delete('Track 1')");
    CHECK (session.project().nameOf ({ Kind::track, 3 }) == "Track 7");
    CHECK (session.project().nameOf ({ Kind::track, 5 }) == "Folder 9");
}
