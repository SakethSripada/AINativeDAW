#include "Studio.h"
#include "commands/ProjectFiles.h"
#include "model/ClipTakes.h"
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_templated.hpp>

using namespace daw;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;
using test::beat, test::bar;

namespace
{
struct Studio : test::Studio
{
    /** Records sound on the second track from a place in the song, with a click in it. */
    int record (notation::Ticks from, double seconds, double click = 0.5)
    {
        if (! inputs.isArmed (2)) REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
        moveTo (from);
        REQUIRE (recorder.start());
        play (seconds, {}, { click });
        const auto clips = stop();
        REQUIRE (clips.size() == 1);
        return clips.front().number;
    }

    clips::Clip clip (int number) const             { return clips::find (session.project(), number); }
    std::vector<takes::Take> takesOf (int n) const  { return takes::all (*clip (n).audio); }
    takes::Choice choice (int n) const              { return takes::choiceOf (session.project(), clip (n)); }

    double start (int n) const                      { return beats (clip (n).start); }
    double end (int n) const                        { return beats (clip (n).end()); }

    std::vector<clips::Clip> all() const            { return clips::all (session.project()); }

    /** When the clicks in the song are heard, in beats. */
    std::vector<double> clicks()
    {
        const auto audio = renderAudio (session.project(), { .to = 24.0 });
        std::vector<double> found;
        for (int i = 0; i < audio.getNumSamples(); ++i)
            if (std::abs (audio.getSample (0, i)) > 0.3f && (found.empty() || i / rate * 2.0 - found.back() > 0.1)) found.push_back (i / rate * 2.0);
        return found;
    }
};

/** The library's own matcher for lists only refers to what it compares with, which is gone too early here. */
struct HeardAt : Catch::Matchers::MatcherGenericBase
{
    explicit HeardAt (std::vector<double> b) : beats (std::move (b)) {}

    bool match (const std::vector<double>& found) const
    {
        return std::ranges::equal (found, beats, [] (double a, double b) { return std::abs (a - b) < 0.06; });
    }

    std::string describe() const override       { return "is heard at " + Catch::StringMaker<std::vector<double>>::convert (beats); }

    std::vector<double> beats;
};

HeardAt heardAt (std::vector<double> beats)     { return HeardAt (std::move (beats)); }
const auto isNear = [] (double value) { return Approx (value).margin (0.06); };
}

TEST_CASE_METHOD (Studio, "five recordings of one place are five whole takes, and one is heard", "[recording][takes]")
{
    // People never start and stop at the same moments.
    record (4 * beat, 4.0, 0.5);
    record (4 * beat, 4.3, 1.0);
    record (3 * beat, 4.2, 1.5);
    record (4 * beat, 3.6, 2.0);
    const int last = record (4 * beat, 4.1, 2.5);

    REQUIRE (all().size() == 2);                    // the third one began a beat earlier, which goes on playing
    CHECK (start (last) == isNear (4));
    CHECK (end (last) == isNear (12.2));
    CHECK (choice (last).chosen == 5);
    CHECK (choice (last).count == 5);

    const auto takes = takesOf (last);
    const std::array lengths { 8.0, 8.6, 8.4, 7.2, 8.2 };
    for (std::size_t i = 0; i < takes.size(); ++i) CHECK (beats (takes[i].place.length) == isNear (lengths[i]));
    CHECK (beats (takes[2].start) == isNear (3));
    CHECK_THAT (clicks(), heardAt ({ 4 + 5 }));

    // Any of them can be heard, where it was played.
    run ("c" + std::to_string (last) + ".take = 2");
    CHECK_THAT (clicks(), heardAt ({ 4 + 2 }));
    run ("c" + std::to_string (last) + ".take = 3");
    CHECK_THAT (clicks(), heardAt ({ 3 + 3 }));
    CHECK (choice (last).count == 5);
    CHECK (takesOf (last)[0].place.length == takes[0].place.length);
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK_THAT (clicks(), heardAt ({ 4 + 5 }));
}

TEST_CASE_METHOD (Studio, "recording over a part of a clip leaves the rest playing", "[recording][takes]")
{
    const int first = record (0, 10.0, 9.0);        // 20 beats, the click at 18
    const int patch = record (8 * beat, 2.0, 0.5);

    REQUIRE (all().size() == 3);
    CHECK (end (first) == isNear (8));
    CHECK (start (patch) == isNear (8));
    CHECK (end (patch) == isNear (12));
    CHECK (choice (patch).chosen == 2);
    CHECK (beats (takesOf (patch)[0].place.length) == isNear (20));
    CHECK_THAT (clicks(), heardAt ({ 9, 18 }));

    // The old take fills exactly the place of the new one.
    run ("c" + std::to_string (patch) + ".take = 1");
    CHECK (start (patch) == isNear (8));
    CHECK (end (patch) == isNear (12));
    CHECK_THAT (clicks(), heardAt ({ 18 }));

    run ("c" + std::to_string (patch) + ".take = 2");
    CHECK (end (patch) == isNear (12));

    REQUIRE (session.undo());
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    REQUIRE (all().size() == 1);
    CHECK (end (first) == isNear (20));
}

TEST_CASE_METHOD (Studio, "a take that is shorter doesn't make the others shorter", "[recording][takes]")
{
    record (0, 8.0, 7.0);
    const int clip = record (0, 7.8, 0.5);
    const auto name = "c" + std::to_string (clip);
    record (0, 7.6, 0.6);
    const int last = all().back().number;
    const auto lastName = "c" + std::to_string (last);

    for (int i = 0; i < 2; ++i)
        for (int take : { 1, 2, 3 }) run (lastName + ".take = " + std::to_string (take));

    run (lastName + ".take = 1");
    CHECK (beats (takesOf (last)[0].place.length) == isNear (16));
    CHECK (beats (takesOf (last)[1].place.length) == isNear (15.6));
    CHECK (beats (takesOf (last)[2].place.length) == isNear (15.2));
    CHECK (all().size() == 1);
    CHECK_THAT (read (lastName), ContainsSubstring ("take=1/3") && ContainsSubstring ("take 3 1..4.4"));
    CHECK (! session.run (lastName + ".take = 4", {}));
}

TEST_CASE_METHOD (Studio, "parts of a clip can each play another take", "[recording][takes]")
{
    record (0, 8.0, 1.0);
    const int first = record (0, 8.0, 5.0);
    const auto name = "c" + std::to_string (first);
    run ("d = clip.split(" + name + ", at=3)\n" + name + ".take = 1");
    CHECK_THAT (clicks(), heardAt ({ 2, 10 }));
    CHECK (end (first) == isNear (8));

    // Trimming it by hand makes the place itself smaller, for every take.
    run ("clip.trim(" + name + ", start=2)\n" + name + ".take = 2");
    CHECK (start (first) == isNear (4));
    CHECK (end (first) == isNear (8));
    CHECK (beats (takesOf (first)[0].place.length) == isNear (16));

    run ("clip.move(" + name + ", to=11)\n" + name + ".take = 1\nclip.trim(" + name + ", start=9)");
    CHECK_THAT (clicks(), heardAt ({ 10, 38 }));
}

TEST_CASE_METHOD (Studio, "takes stay in place when the tempo changes, and are saved", "[recording][takes]")
{
    record (0, 8.0, 5.0);
    const int patch = record (8 * beat, 2.0, 0.5);
    run ("song.tempo = 60");
    const auto name = "c" + std::to_string (patch);
    run (name + ".take = 1");

    // The middle of the first recording is still heard here: its fourth second.
    CHECK (start (patch) == isNear (8));
    CHECK (takesOf (patch)[0].place.reading.offset == Approx (0).margin (0.01));
    CHECK (audioclips::timingOf (*clip (patch).audio).secondsAt (clip (patch).start) == Approx (4.0).margin (0.02));

    const juce::TemporaryFile file (".daw");
    REQUIRE (projectfile::save (session.project(), file.getFile()));
    const auto opened = projectfile::open (*engine, file.getFile());
    REQUIRE (opened);
    const auto again = clips::find (**opened, patch);
    CHECK (takes::choiceOf (**opened, again).count == 2);
    CHECK (takes::choose (**opened, again, 2));
    CHECK (! audioclips::isMissing (*clips::find (**opened, patch).audio));
}

TEST_CASE_METHOD (Studio, "the files of all takes belong to the project", "[recording][takes]")
{
    record (0, 2.0);
    const int clip = record (0, 2.0);
    const auto uses = commands::filesUsed (session.project());
    REQUIRE (uses.size() == 2);
    CHECK (uses[0].file != uses[1].file);

    const juce::TemporaryFile elsewhere (".wav");
    REQUIRE (uses[0].file.copyFileTo (elsewhere.getFile()));
    run (commands::scriptToReplace (session.project(), { { uses[0].file, elsewhere.getFile() } }));
    CHECK (commands::filesUsed (session.project())[0].file == elsewhere.getFile());
    CHECK (choice (clip).chosen == 2);
    run ("c" + std::to_string (clip) + ".take = 1");
    CHECK (audioclips::fileOf (*this->clip (clip).audio) == elsewhere.getFile());
}

TEST_CASE_METHOD (Studio, "going around some bars, each round is a take", "[recording][takes]")
{
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    transport.setLoopRange ({ 4 * beat, 8 * beat });
    moveTo (5 * beat);
    transport.play();
    play (0.5);
    REQUIRE (recorder.start());

    // One second to the end of the loop, two whole rounds, and a little more.
    play (5.4, {}, { 0.5, 2.0, 3.5, 5.2 });
    const int clip = stop().front().number;

    const auto takes = takesOf (clip);
    REQUIRE (takes.size() == 4);
    CHECK (beats (takes[0].start) == isNear (6));
    CHECK (beats (takes[0].end()) == isNear (8));
    CHECK (beats (takes[1].start) == isNear (4));
    CHECK (beats (takes[1].end()) == isNear (8));
    CHECK (beats (takes[3].start) == isNear (4));
    CHECK (beats (takes[3].end()) == isNear (4.8));

    CHECK (choice (clip).chosen == 3);              // the last that was played to its end
    CHECK_THAT (clicks(), heardAt ({ 5 }));
    run ("c" + std::to_string (clip) + ".take = 2");
    CHECK_THAT (clicks(), heardAt ({ 6 }));
    run ("c" + std::to_string (clip) + ".take = 1");
    CHECK_THAT (clicks(), heardAt ({ 7 }));
}

TEST_CASE_METHOD (Studio, "passes of notes are added up, or kept as takes", "[recording][takes]")
{
    REQUIRE (inputs.arm (1));
    transport.setLoopRange ({ 0, 4 * beat });
    recorder.setKeepsPassesAsTakes (true);
    REQUIRE (recorder.start());
    play (3.9, { { 0.5, 0.7, 36 }, { 3.0, 3.2, 38 } });
    const int clip = stop().front().number;

    CHECK (choice (clip).chosen == 2);
    CHECK (choice (clip).count == 2);
    const auto played = [&] { return notesOf (Project::numberOf (this->clip (clip).notes.pattern)); };
    REQUIRE (played().size() == 1);
    CHECK (played()[0].pitch == 38);
    CHECK (all().size() == 1);

    run ("c" + std::to_string (clip) + ".take = 1");
    REQUIRE (played().size() == 1);
    CHECK (played()[0].pitch == 36);

    // A copy with notes of its own takes the place of the one it was made from.
    run ("clip.unique(c" + std::to_string (clip) + ")");
    CHECK (choice (clip).chosen == 1);
    CHECK (choice (clip).count == 2);
    CHECK_THAT (read ("c" + std::to_string (clip)), ContainsSubstring ("take=1/2"));

    recorder.setKeepsPassesAsTakes (false);
    moveTo (0);
    REQUIRE (recorder.start());
    play (1.9, { { 1.5, 1.7, 40 } });
    stop();
    CHECK (played().size() == 2);
    CHECK (choice (clip).count == 2);
}

TEST_CASE_METHOD (Studio, "recording goes on past the end of the song and in an empty one", "[recording]")
{
    record (0, 6.0);
    CHECK (end (all().front().number) == isNear (12));
    REQUIRE (session.undo());

    run ("clip.add(Keys, at=1, len=8bar, notes='C4@1')");
    CHECK (transport.isLooping());
    const int song = record (0, 40.0);
    CHECK (end (song) == isNear (80));              // 20 bars
    CHECK (choice (song).count == 1);
    CHECK (songloop::songEnd (session.project()) == 20 * bar);
    CHECK (transport.isLooping());
}

TEST_CASE_METHOD (Studio, "changing what is looped never ends a recording", "[recording][loop]")
{
    run ("clip.add(Keys, at=1, len=8bar, notes='C4@1')");
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    const bool isAround = GENERATE (false, true);
    CAPTURE (isAround);
    if (isAround) transport.setLoopRange ({ 0, 2 * bar });

    REQUIRE (recorder.start());
    play (1.0, {}, { 0.5 });
    const std::array<std::function<void()>, 6> changes { [this] { transport.setLooping (! transport.isLooping()); }, [this] { transport.setLoopMode (LoopMode::song); },
                                                         [this] { transport.setLoopRange ({ 3 * bar, 4 * bar }); }, [this] { transport.setLoopedClip (1); },
                                                         [this] { transport.setLooping (true); }, [this] { transport.borrowLoop (Transport::Range { bar, 2 * bar }); } };
    for (auto& change : changes)
    {
        change();
        play (0.25);
        REQUIRE (recorder.isRecording());
    }

    play (0.5);
    const int clip = stop().front().number;
    CHECK (start (clip) == isNear (0));
    CHECK (end (clip) == isNear (6));
    CHECK (choice (clip).count == 1);

    // Afterward it is as it was chosen.
    CHECK (transport.isLooping());
    CHECK (transport.loopMode() == LoopMode::clip);
}

TEST_CASE_METHOD (Studio, "takes that begin before the song play the same after their clip was moved", "[recording][takes]")
{
    record (0, 8.0, 5.0);                               // the click at beat 10
    const int last = record (8 * beat, 2.0, 0.5);       // and at beat 9
    const auto name = "c" + std::to_string (last);

    // The first take, eight beats longer than the place on the left, now begins before the song.
    run ("clip.move(" + name + ", to=1)");
    CHECK_THAT (clicks(), heardAt ({ 1 }));
    run (name + ".take = 1");
    CHECK (start (last) == isNear (0));
    CHECK (end (last) == isNear (4));
    CHECK_THAT (clicks(), heardAt ({ 2 }));
    run (name + ".take = 2");
    CHECK_THAT (clicks(), heardAt ({ 1 }));

    // And back to where it was played.
    run (name + ".take = 1; clip.move(" + name + ", to=9)");
    CHECK_THAT (clicks(), heardAt ({ 34 }));
}

TEST_CASE_METHOD (Studio, "takes go along to a place with another tempo", "[recording][takes]")
{
    record (0, 8.0, 5.0);
    const int patch = record (8 * beat, 2.0, 0.5);
    const auto name = "c" + std::to_string (patch);
    run ("tempo.set(at=9, bpm=60)");

    const auto secondAtStart = [&] (int n) { return audioclips::timingOf (*clip (n).audio).secondsAt (clip (n).start); };
    run ("clip.copy(" + name + ", to=11)\nclip.move(" + name + ", to=9)");
    const auto all = this->all();
    const int copy = all.back().number;
    REQUIRE (copy != patch);

    for (int n : { patch, copy })
    {
        CAPTURE (n);
        const auto placed = clip (n).start;
        const double heard = secondAtStart (n);
        run ("c" + std::to_string (n) + ".take = 1");
        CHECK (clip (n).start == placed);
        CHECK (secondAtStart (n) == Approx (4.0).margin (0.03));        // the second that was behind it
        run ("c" + std::to_string (n) + ".take = 2");
        CHECK (secondAtStart (n) == Approx (heard).margin (0.01));
    }
}

TEST_CASE_METHOD (Studio, "a recording made while another place waits goes around what is heard", "[recording][loop]")
{
    run ("clip.add(Keys, at=1, len=2bar, notes='C4@1')");
    REQUIRE (inputs.arm (2, inputs.audioInputs().front().id));
    transport.setLoopedClip (1);
    moveTo (0);
    transport.play();
    play (0.5);
    run ("clip.move(c1, to=5)");
    transport.refreshLoop();
    play (0.05);
    REQUIRE (transport.playingLoop() == Transport::Range { 0, bar });         // its notes are a bar long
    REQUIRE (transport.loopRange().start == 4 * bar);

    REQUIRE (recorder.start());
    CHECK (transport.loopRange() == Transport::Range { 0, bar });
    play (5.0, {}, { 0.5 });
    const int clip = stop().front().number;
    CHECK (start (clip) == isNear (0));
    CHECK (end (clip) == isNear (4));
    CHECK (transport.loopRange().start == 4 * bar);
}

TEST_CASE_METHOD (Studio, "repeating a song leaves no scrap of a recording behind", "[recording][sections]")
{
    const int clip = record (0, 4.1);                   // two bars and a little
    CHECK (end (clip) == isNear (8.2));
    run ("song.repeat(to=8bar)");
    CHECK (all().size() == 4);
    for (auto& c : all()) CHECK (c.end() <= 8 * bar);
    CHECK (songloop::songEnd (session.project()) == 8 * bar);
}
