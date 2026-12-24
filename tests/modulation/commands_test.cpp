#include "ModulationFixture.h"
#include "commands/ModulationCommands.h"
#include <catch2/catch_approx.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using namespace daw;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

namespace
{
struct Fixture : test::ModulationFixture
{
    /** A bass with a filter, d1, and an LFO, m1. */
    void addBass()      { run ("t = track.add('Bass'); f = device.add(t, 'filter'); f.cutoff = 800Hz; m = mod.add(t, lfo, 'Wobble')"); }
};
}

TEST_CASE_METHOD (Fixture, "routes are read from both ends", "[modulation]")
{
    addBass();
    run ("mod.route(m1, d1.cutoff, 40%); mod.route(m1, t1.vol, -12.5%, curve=0.5)");
    CHECK_THAT (get ("d1"), ContainsSubstring ("cutoff=800Hz"));
    CHECK_THAT (get ("d1"), ContainsSubstring ("moved: cutoff by m1 +40%"));
    CHECK_THAT (get ("t1"), ContainsSubstring ("moved: vol by m1 -12.5% curve=0.5"));
    CHECK_THAT (get ("m1"), ContainsSubstring ("m1 lfo on=t1 \"Wobble\""));
    CHECK_THAT (get ("m1"), ContainsSubstring ("> d1.cutoff +40%, t1.vol -12.5% curve=0.5"));
    CHECK (get ("modulators") == get ("m1"));
    CHECK (get ("Wobble") == get ("m1"));

    run ("mod.route(m1, d1.resonance, 10%, curve=1)");
    CHECK_THAT (get ("m1"), ContainsSubstring ("d1.resonance +10% curve=1"));
    run ("mod.clear(m1, d1.resonance)");

    run ("mod.route(m1, d1.cutoff, -10%)");
    CHECK_THAT (get ("m1"), ContainsSubstring ("d1.cutoff -10%"));
    run ("mod.clear(m1, d1.cutoff)");
    CHECK (! contains (get ("d1"), "moved"));
    run ("mod.clear(m1)");
    CHECK_THAT (get ("m1"), ContainsSubstring ("moves nothing"));
}

TEST_CASE_METHOD (Fixture, "a route can be given by the value to reach", "[modulation]")
{
    addBass();
    run ("m = mod.add(t1, macro); mod.route(m, d1.cutoff, to=4kHz); m.value = 100%");
    auto& cutoff = *session.project().device (1)->getAutomatableParameterByID ("cutoff");
    auto& range = cutoff.valueRange;
    const auto amount = cutoff.getAssignments().getFirst()->value.get();
    CHECK (range.convertFrom0to1 (range.convertTo0to1 (800.0f) + amount) == Approx (4000.0f).epsilon (0.001));
}

TEST_CASE_METHOD (Fixture, "loops are refused by name", "[modulation]")
{
    addBass();
    run ("a = mod.add(t1, macro); b = mod.add(t1, macro); mod.route(m1, a.value, 10%); mod.route(a, b.value, 10%)");
    CHECK (contains (errorFrom ("mod.route(m1, m1.length, 10%)"), "m1 can't move itself"));
    CHECK (contains (errorFrom ("mod.route(m3, m1.length, 10%)"), "this would make a loop: m3 > m1 > m2 > m3"));

    // What a follower hears must not depend on what it moves.
    run ("u = track.add('Drums'); e = device.add(u, 'filter'); f = mod.add(t1, follower); mod.route(f, e.cutoff, 20%)");
    CHECK (contains (errorFrom ("g = mod.add(t2, follower); mod.route(g, d1.cutoff, 20%)"), "feedback loop: t1 > t2 > t1"));
    CHECK (contains (errorFrom ("d1.sidechain = t2; g = mod.add(t2, follower); g.source = t2; mod.route(g, d1.cutoff, 20%)"), "loop"));
    CHECK (contains (errorFrom ("g = mod.add(master, follower); mod.route(g, d1.cutoff, 20%)"), "can't follow the master"));
    CHECK (contains (errorFrom ("send = track.add('Room'); g = track.group('All', [t1]); h = mod.add(t1, follower); h.source = g; mod.route(h, d1.cutoff, 5%)"), "loop"));

    // Through another modulator too.
    CHECK (contains (errorFrom ("g = mod.add(t2, follower); mod.route(g, m1.smooth, 20%); mod.route(m1, d1.cutoff, 20%)"), "loop"));
    run ("mod.clear(m4); g = mod.add(t2, follower); mod.route(g, d1.cutoff, 20%)");
}

TEST_CASE_METHOD (Fixture, "mistakes are explained", "[modulation]")
{
    addBass();
    CHECK (contains (errorFrom ("mod.add(t1, wobble)"), "there are lfo, steps"));
    CHECK (contains (errorFrom ("mod.route(m1, d1.cutoff)"), "needs either an amount"));
    CHECK (contains (errorFrom ("mod.route(m1, d1.cutoff, 140%)"), "amount"));
    CHECK (contains (errorFrom ("mod.route(m1, m1.seed, 10%)"), "can't be moved"));
    CHECK (contains (errorFrom ("mod.clear(m1, d1.cutoff)"), "doesn't move"));
    CHECK (contains (errorFrom ("m1.curve = '0=0 0.5'"), "is not a point"));
    CHECK (contains (errorFrom ("m1.source = Nowhere"), "Nowhere"));
    CHECK (contains (errorFrom ("m = mod.add(t1, steps); m.values = '100 x'"), "is not a value"));
}

TEST_CASE_METHOD (Fixture, "a copied track gets its own modulators", "[modulation]")
{
    addBass();
    run ("mod.route(m1, d1.cutoff, 40%); k = mod.add(t1, macro); mod.route(k, m1.phase, 30%); f = mod.add(t1, follower); f.source = t1; mod.route(f, d1.resonance, 10%)\n"
         "u = track.add('Other'); mod.route(k, u.pan, 20%); track.copy(t1)");

    CHECK_THAT (get ("t3"), ContainsSubstring ("m4 Wobble m5 Macro m6 Follower"));
    CHECK_THAT (get ("m4"), ContainsSubstring ("> d2.cutoff +40%"));
    CHECK_THAT (get ("m5"), ContainsSubstring ("> m4.phase +30%"));
    CHECK_THAT (get ("m6"), ContainsSubstring ("source=t3"));
    CHECK_THAT (get ("m1"), ContainsSubstring ("> d1.cutoff +40%"));
    CHECK_THAT (get ("t2"), ContainsSubstring ("moved: pan by m2 +20%"));

    // What the copy moved outside of itself is still moved by the original alone.
    CHECK (! contains (get ("t2"), "m5"));

    run ("track.delete(t1)");
    CHECK (! contains (get ("t2"), "moved"));
    CHECK_THAT (get ("m4"), ContainsSubstring ("> d2.cutoff +40%"));
    REQUIRE (session.undo());
    CHECK_THAT (get ("t2"), ContainsSubstring ("moved: pan by m2 +20%"));
    CHECK_THAT (get ("m1"), ContainsSubstring ("> d1.cutoff +40%"));
}

TEST_CASE_METHOD (Fixture, "every source and target survives undo, saving and deletion", "[modulation]")
{
    addBass();
    run ("r = track.add('Room'); send.add(t1, r); mod.add(master, macro)");
    const std::string type = GENERATE ("lfo", "steps", "envelope", "follower", "random", "notes", "macro");
    const std::string target = GENERATE ("d1.cutoff", "d1.type", "t1.vol", "master.pan", "d2.level", "m2.value");
    INFO (type << " > " << target);
    const auto before = flushed();

    run ("m = mod.add(t1, " + type + "); mod.route(m, " + target + ", 25%, curve=-0.4)");
    const auto text = get ("m3");
    CHECK (contains (text, (target + " +25% curve=-0.4").c_str()));

    const auto after = flushed();
    REQUIRE (session.undo());
    CHECK (firstDifference (before, flushed()) == "");
    REQUIRE (session.redo());
    CHECK (firstDifference (after, flushed()) == "");
    CHECK (get ("m3") == text);

    const auto reopened = openProject (*engine, flushed());
    REQUIRE (reopened != nullptr);
    CHECK (commands::describeModulator (*reopened, { Kind::modulator, 3 }) == text);

    run ("mod.delete(m3)");
    CHECK (firstDifference (before, flushed()) == "");
    REQUIRE (session.undo());
    CHECK (get ("m3") == text);
}

TEST_CASE_METHOD (Fixture, "deleting a device takes its routes along", "[modulation]")
{
    addBass();
    run ("mod.route(m1, d1.cutoff, 40%)");
    run ("device.delete(d1)");
    CHECK_THAT (get ("m1"), ContainsSubstring ("moves nothing"));
    REQUIRE (session.undo());
    CHECK_THAT (get ("m1"), ContainsSubstring ("d1.cutoff +40%"));
}

TEST_CASE_METHOD (Fixture, "modulators can be automated", "[modulation]")
{
    addBass();
    run ("automation.set(m1.phase, '1=0% 5=50%')");
    CHECK_THAT (get ("m1"), ContainsSubstring ("automated=phase"));
    CHECK_THAT (get ("t1.automation"), ContainsSubstring ("m1.phase 1=0% 5=50%"));
    CHECK (contains (commands::help ("modulators"), "follower:"));
    CHECK (contains (commands::help ("modulation"), "follower:"));
    CHECK (contains (commands::help ("modulation"), "modulation: Chorus"));        // the effect of that name
    CHECK (contains (commands::help ("lfo"), "smooth:"));
}
