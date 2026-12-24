#include "commands/SessionFixture.h"
#include "model/Patterns.h"

/** Note clips that go to another track. */
using namespace daw;

namespace
{
struct Fixture : test::SessionFixture
{
    Fixture()       { run ("a = sound.add('Pure Sub'); b = sound.add('Glass Bell'); c = clip.add(a, at=1, len=1bar, notes='C2@1')"); }

    std::size_t notes (int track)
    {
        return patterns::notesOn (dynamic_cast<const te::AudioTrack&> (*session.project().track (track))).size();
    }
};
}

TEST_CASE_METHOD (Fixture, "a note clip takes its notes to another track", "[clips]")
{
    const auto before = saved (session.project());
    const auto moved = run ("clip.move(c1, to=3, track=t2)");
    CHECK (moved.notices.empty());
    CHECK (notes (1) == 0);
    CHECK (notes (2) == 1);
    CHECK (contains (get ("c1"), "t2"));
    CHECK (contains (get ("c1"), "pat1"));
    CHECK (contains (get ("pat1.notes"), "C2@1"));               // no longer the root of the track

    run ("notes.add(pat1, 'G2@2:1')");                          // and is written on there
    CHECK (notes (2) == 2);
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (firstDifference (saved (session.project()), before) == "");
}

TEST_CASE_METHOD (Fixture, "a linked clip that moves alone gets its own notes and leaves the others", "[clips]")
{
    run ("clip.place(pat1, at=5); clip.place(pat1, at=9)");
    const auto moved = run ("clip.move(c2, to=5, track=t2)");
    REQUIRE (moved.notices.size() == 1);
    CHECK (contains (moved.notices.front(), "unlinked"));
    CHECK (notes (1) == 2);
    CHECK (notes (2) == 1);
    run ("notes.add(pat2, 'G2@2:1')");
    CHECK (notes (1) == 2);
    CHECK (notes (2) == 2);
}

TEST_CASE_METHOD (Fixture, "linked clips that move together stay linked", "[clips]")
{
    run ("clip.place(pat1, at=5)");
    CHECK (run ("clip.move([c1, c2], to=1, track=t2)").notices.empty());
    CHECK (notes (2) == 2);
    CHECK_FALSE (contains (get ("patterns"), "pat2"));

    // Two of three share one copy.
    run ("clip.place(pat1, at=9)");
    run ("clip.move([c1, c2], to=1, track=t1)");
    CHECK (notes (1) == 2);
    CHECK (notes (2) == 1);
    CHECK_FALSE (contains (get ("patterns"), "pat3"));
}

TEST_CASE_METHOD (Fixture, "clips don't go where nothing could play them", "[clips]")
{
    run ("r = track.add('Echo'); send.add(t2, to=r); k = track.add('K'); device.add(k, 'drum'); g = track.group('Beat', [k]); clip.add(g, at=1, len=1bar, notes='K: 1')");
    CHECK (contains (errorFrom ("clip.move(c1, to=1, track=t3)"), "only plays what is sent to it"));
    CHECK (contains (errorFrom ("clip.move(c1, to=1, track=t5)"), "is a group"));
    CHECK (contains (errorFrom ("clip.move(c2, to=1, track=t1)"), "whole group"));
}
