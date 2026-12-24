#include "commands/SessionFixture.h"
#include "recording/Knobs.h"
#include <catch2/catch_approx.hpp>
#include <set>

using namespace daw;
using Catch::Approx;

namespace
{
struct Fixture : test::SessionFixture
{
    Ref current { Kind::track, 1 };
    recording::Knobs knobs { session, [this] { return current; } };
    juce::File general = controls::generalLinksFile (*engine);

    Fixture()
    {
        general.deleteFile();
        run ("k = track.add('Kick'); f = device.add(k, 'filter'); s = track.add('Snare'); g = device.add(s, 'filter')");
    }

    ~Fixture()      { general.deleteFile(); }

    void turn (int cc, std::initializer_list<int> positions, int channel = 1)
    {
        for (int position : positions) { knobs.moved (cc, channel, position); knobs.handleNow(); }
    }

    double level (const char* property)     { return std::stod (valueOf (property)); }
};
}

TEST_CASE_METHOD (Fixture, "the next knob that moves is connected, and moves the value", "[knobs]")
{
    knobs.learn ({ { Kind::track, 1 }, "vol" }, false);
    turn (21, { 60 });
    CHECK_FALSE (knobs.learning());
    CHECK (contains (get ("knobs"), "cc21 channel 1 t1.vol"));

    const auto revision = session.revision();
    turn (21, { 70, 90, 127 });
    CHECK (level ("t1.vol") == Approx (6).margin (0.1));
    knobs.finishTurn();
    CHECK_FALSE (session.isInGesture());
    CHECK (session.revision() == revision + 1);            // all of it is one step
    REQUIRE (session.undo());
    CHECK (level ("t1.vol") == Approx (0).margin (0.01));

    REQUIRE (session.undo());
    CHECK (get ("knobs") == "none");
    REQUIRE (session.redo());
    CHECK (contains (get ("knobs"), "t1.vol"));
}

TEST_CASE_METHOD (Fixture, "a knob takes hold where the value is, so that nothing jumps", "[knobs]")
{
    run ("knob.connect(t1.pan, cc=10)");
    turn (10, { 0, 20 });
    CHECK (level ("t1.pan") == 0);
    turn (10, { 80 });                                      // past the middle
    CHECK (level ("t1.pan") > 0.2);
    knobs.finishTurn();

    // On any channel, unless one is given.
    run ("t1.pan = 0; knob.connect(t1.pan, cc=10, channel=3)");
    turn (10, { 50, 90 }, 2);
    CHECK (level ("t1.pan") == 0);
    turn (10, { 50, 90 }, 3);
    CHECK (level ("t1.pan") > 0.2);
}

TEST_CASE_METHOD (Fixture, "a knob for all projects moves the track being worked on", "[knobs]")
{
    run ("knob.connect(d1.cutoff, cc=74, everywhere=on)");
    CHECK (contains (get ("knobs"), "cc74 filter.cutoff of the track being worked on, in all projects"));
    const auto first = valueOf ("d1.cutoff"), second = valueOf ("d2.cutoff");
    current = { Kind::track, 2 };
    turn (74, { 0, 127, 100 });
    CHECK (valueOf ("d1.cutoff") == first);
    CHECK (valueOf ("d2.cutoff") != second);
    knobs.finishTurn();

    commands::Session other (newProject());
    CHECK (contains (*commands::read (other, "knobs"), "filter.cutoff"));
    run ("knob.disconnect(d1.cutoff, everywhere=on)");
    CHECK (get ("knobs") == "none");
}

TEST_CASE_METHOD (Fixture, "knobs are saved with the project and only move what can move", "[knobs]")
{
    run ("knob.connect(t1.vol, cc=7)");
    const auto copy = session.project().createCopyForChecking();
    REQUIRE (controls::linksOf (*copy).size() == 1);
    CHECK (controls::linksOf (*copy).front().knob.number == 7);
    CHECK (contains (errorFrom ("knob.connect(t1.name, cc=7)"), "can't be moved"));
    CHECK (contains (errorFrom ("knob.disconnect(t2.vol)"), "has no knob"));

    // What is gone takes its knob along.
    run ("track.delete(t1)");
    CHECK (get ("knobs") == "none");
}

TEST_CASE_METHOD (Fixture, "a knob goes through choices and switches", "[knobs]")
{
    run ("knob.connect(d1.type, cc=30); knob.connect(d1.cutoff, cc=31)");
    std::set<std::string> seen;
    for (int position = 0; position < 128; ++position) { turn (30, { position }); seen.insert (valueOf ("d1.type")); }
    CHECK (seen.size() > 2);
    const auto last = valueOf ("d1.type");
    for (int position = 127; position >= 0; --position) turn (30, { position });
    CHECK (valueOf ("d1.type") != last);
}

TEST_CASE_METHOD (Fixture, "the main fader keeps its knob in all projects", "[knobs]")
{
    run ("knob.connect(master.vol, cc=5, everywhere=on)");
    CHECK (contains (get ("knobs"), "cc5 master.vol, in all projects"));
    turn (5, { 127, 60 });
    CHECK (level ("master.vol") < -3);
    CHECK (level ("t1.vol") == 0);
}
