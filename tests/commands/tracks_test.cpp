#include "SessionFixture.h"
#include "commands/ClipCommands.h"
#include "model/Patterns.h"

using namespace daw;

namespace
{
struct Fixture : test::SessionFixture
{
    std::string solos()
    {
        std::string text;
        for (auto* t : session.project().tracks()) if ((bool) t->state[te::IDs::solo]) text += t->getName().toStdString();
        return text;
    }

    /** The names in the order of the list, with a dot for each group they are in. */
    std::string order()
    {
        std::string text;
        for (auto* t : session.project().tracks())
        {
            for (auto* p = t->getParentTrack(); p != nullptr; p = p->getParentTrack()) text += ".";
            text += t->getName().toStdString() + " ";
        }
        return text;
    }

    /** When and how high everything on a track plays. */
    std::vector<std::tuple<notation::Ticks, notation::Ticks, int, int>> notes (const char* name)
    {
        std::vector<std::tuple<notation::Ticks, notation::Ticks, int, int>> list;
        auto* track = dynamic_cast<te::AudioTrack*> (session.project().track (session.project().find (name, { Kind::track })->number));
        for (auto& n : patterns::notesOn (*track)) list.push_back ({ n.start, n.end, n.pitch, n.velocity });
        return list;
    }
};
}

TEST_CASE_METHOD (Fixture, "clips that are called like their track are renamed with it, and others aren't", "[tracks]")
{
    run ("a = track.add('Lead'); clip.add(a, at=1, notes='C4@1'); clip.add(a, at=2, notes='C4@1'); clip.add(a, at=3, notes='C4@1', name='Solo'); clip.add(a, at=4, notes='C4@1', name='Lead line')\n"
         "b = track.add('Bass'); clip.add(b, at=1, notes='C2@1', name='Lead 7')");
    const auto names = [&]
    {
        std::vector<std::string> list;
        for (int i = 1; i <= 5; ++i) list.push_back (session.project().nameOf ({ Kind::pattern, i }));
        return list;
    };
    const auto before = names();
    CHECK (before == std::vector<std::string> { "Lead", "Lead 2", "Solo", "Lead line", "Lead 7" });
    run ("t1.name = 'Flute'");
    CHECK (names() == std::vector<std::string> { "Flute", "Flute 2", "Solo", "Lead line", "Lead 7" });
    REQUIRE (session.undo());
    CHECK (names() == before);
}

TEST_CASE_METHOD (Fixture, "isolating a track gives back exactly the solos there were", "[tracks]")
{
    run ("a = track.add('A'); b = track.add('B'); c = track.add('C'); a.solo = on; b.solo = on");
    run ("track.isolate(t3)");
    CHECK (solos() == "C");
    run ("track.isolate(t3)");
    CHECK (solos() == "AB");

    // From one to the next, the solos from before the first are remembered.
    run ("track.isolate(t3)");
    run ("track.isolate(t1)");
    CHECK (solos() == "A");
    run ("track.isolate(t1)");
    CHECK (solos() == "AB");

    // Solos set by hand in between count.
    run ("track.isolate(t3)");
    run ("t2.solo = on");
    run ("track.isolate(t3)");
    CHECK (solos() == "C");
    run ("track.isolate(t3)");
    CHECK (solos() == "BC");

    run ("track.unsolo()");
    CHECK (solos().empty());
    run ("track.isolate(t2)");
    run ("track.isolate(t2)");
    CHECK (solos().empty());
    while (session.canUndo() && session.undoableSteps().size() > 1) REQUIRE (session.undo());
    CHECK (solos() == "AB");
}

TEST_CASE_METHOD (Fixture, "ungrouping leaves every track playing what it played", "[tracks]")
{
    run ("a = track.add('Kick'); b = track.add('Hat'); g = track.group('Beat', [a, b]); l = track.add('Lead')\n"
         "p = pattern.add(g, len=1bar, notes='Kick: 1 3\nHat: 1..4.5/.5'); p.swing = 60%\n"
         "clip.place(p, at=1, len=4bar); m = clip.place(p, at=6, len=2bar, offset=2); clip.add(a, at=9, notes='2'); clip.add(l, at=1, notes='C4@1')");
    const auto kick = notes ("Kick"), hat = notes ("Hat");
    REQUIRE (kick.size() > 8);
    const auto before = state();

    run ("track.ungroup(t3)");
    CHECK (order() == "Kick Hat Lead ");
    CHECK (notes ("Kick") == kick);
    CHECK (notes ("Hat") == hat);
    REQUIRE (session.undo());
    CHECK (state() == before);
    CHECK (contains (errorFrom ("track.ungroup(t4)"), "is not a group"));
}

TEST_CASE_METHOD (Fixture, "tracks go to the top or the bottom of a group", "[tracks]")
{
    run ("a = track.add('A'); b = track.add('B'); g = track.group('G', [a, b]); c = track.add('C')");
    run ("track.move(t4, in=t3, top=on)");
    CHECK (order() == "G .C .A .B ");
    run ("track.move(t4, in=t3)");
    CHECK (order() == "G .A .B .C ");
}

TEST_CASE_METHOD (Fixture, "a solo set by hand is what there was before, also if it was the isolated one", "[tracks]")
{
    run ("a = track.add('A'); b = track.add('B'); b.solo = on");
    run ("track.isolate(t1)");
    run ("t1.solo = off");
    run ("t1.solo = on");
    run ("track.isolate(t1)");
    run ("track.isolate(t1)");
    CHECK (solos() == "A");
}

TEST_CASE_METHOD (Fixture, "a clip that undo brought back is still found after others came and went", "[tracks]")
{
    // From a file, because the engine only chooses where its numbers start when it needs the first one.
    run ("g = track.add('Beat'); clip.add(g, at=1, len=4bar, notes='1 3')");
    commands::Session opened (session.project().createCopyForChecking());
    REQUIRE (opened.run ("track.delete(t1)", {}));
    REQUIRE (opened.run ("t = track.add('New'); clip.add(t, at=1, notes='1')", {}));
    while (opened.canUndo()) REQUIRE (opened.undo());

    REQUIRE (opened.beginGesture ("Paint"));
    for (int i = 0; i < 8; ++i) REQUIRE (opened.updateGesture<commands::ClipCopy> ({ { { 1 } }, { 9 }, 1 + i }));
    opened.cancelGesture();
    REQUIRE (opened.project().clipsNumbered (1).size() == 1);
    CHECK (opened.run ("clip.move(c1, to=2)", {}));
}

TEST_CASE_METHOD (Fixture, "a copy of a track in a group plays what the group's clips have for it", "[tracks]")
{
    run ("k = track.add('Kick'); h = track.add('Hat'); g = track.group('Beat', [k, h]); g.color = '#123456'; clip.add(g, at=1, len=2bar, notes='Kick: 1 3\nHat: 2')");
    const auto kick = notes ("Kick");
    run ("track.copy(t1, name='Kick 2')");
    CHECK (notes ("Kick 2") == kick);
    CHECK (notes ("Hat").size() == 2);
    REQUIRE (session.undo());
    CHECK (notes ("Kick") == kick);

    run ("track.ungroup(t3)");
    CHECK (get ("t1.color") == "t1.color=#123456");
}

TEST_CASE_METHOD (Fixture, "a clip's own pattern can be cropped to what it plays", "[tracks]")
{
    run ("k = track.add('Kick'); clip.add(k, at=1, len=6bar, notes='1 | 2 | 3 | 4')");
    const auto before = notes ("Kick");
    run ("p = clip.split(c1, at=4); clip.unique(p, crop=on)");
    CHECK (notes ("Kick") == before);
    CHECK (get ("pat2.len") == "pat2.len=12");
    run ("q = clip.split(c1, at=2.2)");
    CHECK (contains (errorFrom ("clip.unique(c3, crop=on)"), "leave out crop"));
}
