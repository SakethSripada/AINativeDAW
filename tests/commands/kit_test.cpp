#include "commands/SessionFixture.h"
#include "commands/DrumLanes.h"

/** Writing drums for a kit, which takes the names of its drums instead of keys. */
using namespace daw;
using daw::test::SessionFixture;

TEST_CASE_METHOD (SessionFixture, "notes for a kit are written and read by the names of its drums", "[kit][notes]")
{
    run ("k = sound.add('Dry Funk Kit'); clip.add(k, at=1, len=2bar, loop=1bar, notes='kick: 1 2.75; snare(v110): 2 4; hat(v80): 1..4.5/.5; openhat: 4.5')");
    const auto text = get ("pat1.notes");
    INFO (text);
    CHECK (contains (text, "kick: 1 2.75"));
    CHECK (contains (text, "snare(v110): 2 4"));
    CHECK (contains (text, "openHat: 4.5"));
    CHECK (contains (get ("t1"), "kind=drums"));

    // What is printed can be written again, and keys work as anywhere.
    run ("p = pattern.add(t1, len=1bar, notes='C2@1 C2@2.75 D2@2:.25v110')");
    CHECK (contains (get ("pat2.notes"), "kick: 1 2.75"));

    run ("notes.map(pat1, where='hat', vel=50)");
    const auto softer = get ("pat1.notes");
    CHECK (contains (softer, "hat(v50)"));
    CHECK (contains (softer, "snare(v110): 2 4"));
    run ("notes.delete(pat1, where='kick')");
    CHECK_FALSE (contains (get ("pat1.notes"), "kick"));

    CHECK (contains (errorFrom ("notes.add(pat1, 'gong: 1')"), "openHat"));
}

TEST_CASE_METHOD (SessionFixture, "a melody on another track keeps its plain notes", "[kit][notes]")
{
    run ("b = sound.add('Pure Sub'); clip.add(b, at=1, len=1bar, notes='C2@1 E2@3')");
    CHECK_FALSE (contains (get ("pat1.notes"), "kick"));
    CHECK (contains (errorFrom ("notes.add(pat1, 'kick: 1')"), "no lane"));
}
