#include "EngineFixture.h"
#include "commands/ClipCommands.h"
#include "commands/NoteCommands.h"
#include "commands/PatternCommands.h"
#include "commands/Query.h"
#include "commands/Session.h"
#include "model/Patterns.h"

using namespace daw;
using namespace daw::commands;

namespace
{
struct Fixture : test::EngineFixture, Session::Listener
{
    Session session { newProject() };
    std::vector<Change> previewed;
    int previews = 0, steps = 0;

    Fixture()
    {
        REQUIRE (session.run ("k = track.add('Kick'); c = clip.add(k, at=1, len=2bar, notes='1 3'); d = clip.add(k, at=5, notes='1')", {}));
        session.addListener (this);
    }

    ~Fixture() override                                                 { session.removeListener (this); }
    void projectChanged (const Step&) override                          { ++steps; }
    void projectPreviewed (const std::vector<Change>& c) override       { ++previews; previewed = c; }

    std::string get (const char* query)
    {
        const auto text = read (session, query);
        REQUIRE (text);
        return text->substr (text->find ('\n') + 1);
    }

    static notation::Position bar (int number)      { return { number, notation::ticksPerBeat }; }
};
}

TEST_CASE_METHOD (Fixture, "a gesture previews every update and leaves one undo step", "[commands][gesture]")
{
    const auto revision = session.revision();
    REQUIRE (session.beginGesture ("Move clips"));

    for (int to = 2; to <= 9; ++to)
    {
        REQUIRE (session.updateGesture<ClipMove> ({ { ClipRef { 1 } }, bar (to) }));
        CHECK (get ("c1.start") == "c1.start=" + std::to_string (to));
        CHECK (session.revision() == revision);
    }

    CHECK (previews == 8);
    CHECK (steps == 0);
    session.commitGesture();
    CHECK (steps == 1);
    CHECK (session.revision() == revision + 1);
    CHECK (session.stepsSince (revision).front().label == "Move clips");
    CHECK (session.stepsSince (revision).front().changes.size() == 1);

    REQUIRE (session.undo());
    CHECK (get ("c1.start") == "c1.start=1");
    REQUIRE (session.redo());
    CHECK (get ("c1.start") == "c1.start=9");
}

TEST_CASE_METHOD (Fixture, "a canceled gesture leaves no trace, and redo still works", "[commands][gesture]")
{
    REQUIRE (session.setProperty ({ Kind::track, 1 }, "vol", "-6"));
    REQUIRE (session.undo());
    const auto revision = session.revision();

    REQUIRE (session.beginGesture ("Copy clips"));
    REQUIRE (session.updateGesture<ClipCopy> ({ { ClipRef { 1 } }, bar (9) }));
    REQUIRE (session.updateGesture<ClipCopy> ({ { ClipRef { 1 } }, bar (10) }));
    CHECK (patterns::placements (session.project()).size() == 3);
    session.cancelGesture();

    CHECK (patterns::placements (session.project()).size() == 2);
    CHECK (session.revision() == revision);
    REQUIRE (previewed.size() == 1);
    CHECK (previewed[0].type == Change::Type::removed);

    REQUIRE (session.redo());
    CHECK (get ("t1.vol") == "t1.vol=-6dB");
}

TEST_CASE ("updates of a gesture reuse the first refs of a project too", "[commands][gesture]")
{
    const auto engine = createEngine ("AINativeDAW-tests");
    Session session (createProject (*engine));
    REQUIRE (session.run ("track.add('A')", {}));
    REQUIRE (session.beginGesture ("Draw clip"));

    for (int beats = 1; beats < 5; ++beats)
    {
        const auto clip = session.updateGesture<ClipAdd> ({ TrackRef { 1 }, Fixture::bar (1), Beats { beats * notation::ticksPerBeat }, {}, {} });
        REQUIRE (clip);
        CHECK (clip->number == 1);
    }

    session.commitGesture();
}

TEST_CASE_METHOD (Fixture, "updates of a gesture reuse the same new refs", "[commands][gesture]")
{
    REQUIRE (session.beginGesture ("Draw clip"));
    int number = 0;

    for (int beats = 1; beats < 5; ++beats)
    {
        const auto clip = session.updateGesture<ClipAdd> ({ TrackRef { 1 }, bar (9), Beats { beats * notation::ticksPerBeat }, {}, {} });
        REQUIRE (clip);
        number = clip->number;
    }

    session.commitGesture();
    CHECK (number == 3);
    CHECK (get ("c3.len") == "c3.len=4");
}

TEST_CASE_METHOD (Fixture, "only the gesture may change the project while it is open", "[commands][gesture]")
{
    REQUIRE (session.beginGesture ("Level"));
    REQUIRE (session.updateGesture ({ { { Kind::track, 1 }, "vol", "-6" } }));

    CHECK (! session.run ("t1.vol = -3", { "Louder", "agent" }));
    CHECK (! session.undo());
    CHECK (! session.beginGesture ("Another"));
    CHECK (get ("t1.vol") == "t1.vol=-6dB");

    // A failed update returns to the start; the next one goes on from there.
    CHECK (! session.updateGesture ({ { { Kind::track, 1 }, "vol", "loud" } }));
    CHECK (get ("t1.vol") == "t1.vol=0dB");
    REQUIRE (session.updateGesture ({ { { Kind::track, 1 }, "vol", "-9" } }));
    session.commitGesture();
    CHECK (get ("t1.vol") == "t1.vol=-9dB");
    CHECK (session.run ("t1.vol = -3", {}));
}

TEST_CASE_METHOD (Fixture, "a gesture that ends where it began is not a step", "[commands][gesture]")
{
    const auto revision = session.revision();
    REQUIRE (session.beginGesture ("Move clips"));
    REQUIRE (session.updateGesture<ClipMove> ({ { ClipRef { 1 } }, bar (4) }));
    REQUIRE (session.updateGesture<ClipMove> ({ { ClipRef { 1 } }, bar (1) }));
    session.commitGesture();
    CHECK (session.revision() == revision);
}

TEST_CASE_METHOD (Fixture, "trimming keeps notes where they are in the song", "[commands]")
{
    const auto heard = [&] (double from)
    {
        std::vector<double> times;
        for (auto& e : render (session.project())) if (e.seconds >= from - 0.001) times.push_back (std::round (e.seconds * 1000.0) / 1000.0);
        return times;
    };

    // A one bar pattern over two bars at 120 BPM: a bar is two seconds.
    CHECK (heard (0) == std::vector { 0.0, 1.0, 2.0, 3.0, 8.0 });
    REQUIRE (session.run ("clip.trim(c1, start=1.2)", {}));
    CHECK (heard (0) == std::vector { 1.0, 2.0, 3.0, 8.0 });
    REQUIRE (session.run ("clip.trim(c1, end=2.3)", {}));
    CHECK (heard (0) == std::vector { 1.0, 2.0, 8.0 });

    // Pulling the start back past the pattern's beginning loops it backward.
    REQUIRE (session.run ("clip.trim(c2, start=4)", {}));
    CHECK (heard (4) == std::vector { 6.0, 8.0 });
    CHECK (! session.run ("clip.trim(c1, start=9)", {}));
}

TEST_CASE_METHOD (Fixture, "notes can be given as values, even when two lanes have one name", "[commands]")
{
    REQUIRE (session.run ("a = track.add('Hat'); b = track.add('Hat'); g = track.group('Beat', [a, b]); p = pattern.add(g)", {}));
    notation::ChannelNotes notes;
    notes[3] = { { 0, 60 }, { 3840, 62 } };
    REQUIRE (session.perform<NotesSet> ({ { { Kind::pattern, 3 } }, { {}, notes } }));

    const auto stored = patterns::notesIn (session.project(), patterns::find (session.project(), 3));
    CHECK (stored.at (2).empty());
    CHECK (stored.at (3) == notes[3]);
}

TEST_CASE_METHOD (Fixture, "device parameters can be dragged like any property", "[commands][gesture]")
{
    REQUIRE (session.run ("d = device.add(t1, 'utility')", {}));
    REQUIRE (session.beginGesture ("Gain"));
    REQUIRE (session.updateGesture ({ { { Kind::device, 1 }, "gain", "-3" } }));
    REQUIRE (session.updateGesture ({ { { Kind::device, 1 }, "gain", "-6" } }));
    CHECK (get ("d1.gain") == "d1.gain=-6dB");
    session.commitGesture();
    REQUIRE (session.undo());
    CHECK (get ("d1.gain") == "d1.gain=0dB");
}

TEST_CASE_METHOD (Fixture, "a placed clip can start inside its pattern", "[commands][clips]")
{
    REQUIRE (session.run ("e = clip.place(pat1, at=9, len=1bar, offset=2)", {}));
    const auto clip = patterns::findPlacement (session.project(), 3);
    REQUIRE (clip);
    CHECK (clip->offset == 2 * notation::ticksPerBeat);
}
