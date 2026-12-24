#include "commands/SessionFixture.h"
#include "commands/TrackSound.h"
#include "library/Catalog.h"
#include "library/KeptSounds.h"
#include "library/TrackPalette.h"
#include "model/Patterns.h"

/** sound.add and sound.use, and what a track says about itself afterward. */
using namespace daw;
using namespace daw::commands;

namespace
{
struct Fixture : test::SessionFixture
{
    const te::Track& track (int number) const       { return *session.project().track (number); }
    TrackSound sound (int number) const             { return soundOf (session.project(), track (number)).value(); }
    std::string kind (int number) const             { return std::string (nameOf (kindOf (session.project(), track (number)))); }
    std::string name (int number) const             { return session.project().nameOf ({ Kind::track, number }); }
    std::uint32_t color (int number) const          { return track (number).getColour().getARGB(); }
};
}

TEST_CASE_METHOD (Fixture, "a sound is added as a track that knows what it plays", "[sounds]")
{
    const auto before = saved (session.project());
    const auto done = run ("b = sound.add('Clean 808'); clip.add(b, at=1, len=4bar, loop=1bar, notes='C2@1')");
    CHECK (done.changes.size() > 1);
    CHECK (name (1) == "Bass");
    CHECK (kind (1) == "melodic");
    CHECK (sound (1).id == "bass808/Clean 808");
    CHECK (sound (1).name == "Clean 808");
    CHECK (sound (1).kind == "bass");
    CHECK (Project::rootPitch (track (1)) == 36);
    CHECK (contains (get ("t1"), "kind=melodic sound=\"Clean 808\""));

    REQUIRE (session.undo());
    CHECK (firstDifference (saved (session.project()), before) == "");
}

TEST_CASE_METHOD (Fixture, "names of new tracks count on, and follow the sound until someone chooses one", "[sounds]")
{
    run ("sound.add('Clean 808'); sound.add('Pure Sub'); sound.add('Glass Bell', name='Mine')");
    CHECK (name (1) == "Bass");
    CHECK (name (2) == "Bass 2");
    CHECK (name (3) == "Mine");

    // Another bass leaves the name, another kind of sound brings its own.
    CHECK (run ("sound.use('Clean 808', on=t2)").notices.empty());
    CHECK (name (2) == "Bass 2");
    const auto changed = run ("sound.use('Glass Bell', on=t2)");
    CHECK (name (2) == "Bell");
    REQUIRE (changed.notices.size() == 1);
    CHECK (contains (changed.notices.front(), "'Bass 2'"));

    // The one a script used before still finds the track by its ref.
    run ("t2.vol = -3dB; sound.use('Pure Sub', on=t2); t2.pan = 10");
    CHECK (name (2) == "Bass 2");

    run ("sound.use('Pure Sub', on=t3)");
    CHECK (name (3) == "Mine");
    run ("t1.name = 'Low'; sound.use('Glass Bell', on=t1)");
    CHECK (name (1) == "Low");

    // A track that was there without sound.add keeps its name too.
    run ("n = track.add('Bass 7'); sound.use('Glass Bell', on=n)");
    CHECK (name (4) == "Bass 7");
}

TEST_CASE_METHOD (Fixture, "using a sound keeps notes, color and what was added", "[sounds]")
{
    run ("b = sound.add('Pure Sub'); clip.add(b, at=1, len=1bar, notes='C2@1 E2@3'); device.add(b, 'gate')");
    const auto colorBefore = color (1);
    const auto notes = get ("pat1.notes");
    run ("sound.use('Glass Bell', on=t1)");
    CHECK (get ("pat1.notes") == notes);
    CHECK (color (1) == colorBefore);
    CHECK (Project::rootPitch (track (1)) == 36);               // its notes are there
    const auto devices = session.project().devicesOn ({ Kind::track, 1 });
    CHECK (std::ranges::any_of (devices, [] (auto* d) { return d->getName() == "Gate"; }));

    run ("e = sound.add('Pure Sub'); sound.use('Glass Bell', on=e)");
    CHECK (Project::rootPitch (track (2)) == 60);
}

TEST_CASE_METHOD (Fixture, "new tracks go where they are asked to, in colors that differ from their neighbors'", "[sounds]")
{
    run ("a = sound.add('Clean 808'); k = track.add('Kick'); g = track.group('Beat', [k]); z = sound.add('Glass Bell')");

    std::vector<std::string> order;
    const auto refs = [&] { order.clear(); for (auto* t : session.project().tracks()) order.push_back (Ref { Kind::track, Project::numberOf (t->state) }.toString()); return order; };
    run ("n = sound.add('Pure Sub', after=t2)");                // the kick is in the group, so it goes below that
    CHECK (track (5).getParentTrack() == nullptr);
    CHECK (refs() == std::vector<std::string> { "t1", "t3", "t2", "t5", "t4" });

    run ("sound.add('Pure Sub', in=t3)");
    CHECK (track (6).getParentTrack() == &track (3));
    run ("sound.add('Pure Sub', in=t3, after=t2)");
    CHECK (refs() == std::vector<std::string> { "t1", "t3", "t2", "t7", "t6", "t5", "t4" });
    CHECK (contains (errorFrom ("sound.add('Pure Sub', in=t3, after=t1)"), "t1 is not in t3"));

    run ("sound.add('Clean 808', after=t1)");
    CHECK (color (8) != color (1));
}

TEST_CASE_METHOD (Fixture, "what can't be a track's sound is refused with the way that works", "[sounds]")
{
    run ("a = track.add('A'); track.group('Group', [a])");
    CHECK (contains (errorFrom ("sound.add('reverb')"), "device.add(t1, 'reverb')"));
    CHECK (contains (errorFrom ("sound.use('Pure Sub', on=t2)"), "is a group"));
    CHECK (contains (errorFrom ("sound.add('Pure Subb')"), "there is no sound"));

    // A sampler has nothing to play yet, which is said and isn't an error.
    const auto added = run ("s = sound.add('sampler')");
    REQUIRE (added.notices.size() == 1);
    CHECK (contains (added.notices.front(), "silent"));
}

TEST_CASE_METHOD (Fixture, "a script and one command at a time give the same project", "[sounds]")
{
    const std::vector<std::string> steps { "b = sound.add('Clean 808')", "c = clip.add(b, at=1, len=8bar, loop=2bar, notes='C2@1')", "sound.use('Pure Sub', on=b)", "clip.split(c, at=5, own=on)" };
    std::string script;
    for (auto& s : steps) script += s + "\n";
    run (script);

    // Between two of them, only the ref of a track is left to go by.
    Session other (newProject());
    for (auto& s : steps) REQUIRE (other.run (juce::String (s).replace ("(b,", "(t1,").replace ("on=b", "on=t1").replace ("(c,", "(c1,").toStdString(), {}));

    auto here = saved (session.project()), there = saved (other.project());
    for (auto* state : { &here, &there }) for (auto* id : { &te::IDs::projectID, &te::IDs::creationTime }) state->removeProperty (*id, nullptr);
    CHECK (firstDifference (there, here) == "");
}

TEST_CASE_METHOD (Fixture, "the kind of a track comes from what is on it", "[sounds][kind]")
{
    run ("e = track.add('Kick'); k = track.add('Piano'); device.add(k, 'drum'); s = track.add('Hit'); d = device.add(s, 'sampler')\n"
         "clip.add(s, at=1, len=1bar, notes='1 3'); r = track.add('Echo'); send.add(k, to=r)");
    CHECK (kind (1) == "empty");                                // its name says nothing
    CHECK (kind (2) == "drums");
    CHECK (kind (3) == "drums");                                // one key only
    CHECK (kind (4) == "return");
    run ("notes.add(pat1, 'G4@1:4')");
    CHECK (kind (3) == "melodic");
}

TEST_CASE_METHOD (Fixture, "a group is Drums only if folding it hides nothing", "[sounds][kind]")
{
    run ("a = track.add('A'); device.add(a, 'drum'); b = track.add('B'); device.add(b, 'drum'); g = track.group('Beat', [a, b]); clip.add(g, at=1, len=1bar, notes='A: 1\nB: 2')");
    CHECK (kind (3) == "drums");

    SECTION ("a clip of one drum alone")        { run ("clip.add(t1, at=3, len=1bar, notes='1')"); }
    SECTION ("something with a melody")         { run ("x = track.add('Keys', in=t3); device.add(x, 'wavetable')"); }
    SECTION ("a track without a sound")         { run ("track.add('Nothing', in=t3)"); }
    CHECK (kind (3) == "group");
    REQUIRE (session.undo());
    CHECK (kind (3) == "drums");
}

TEST_CASE_METHOD (Fixture, "projects from before sounds were remembered say what plays", "[sounds][kind]")
{
    run ("a = track.add('A'); device.add(a, 'wavetable', preset='Glass Bell'); b = track.add('B'); device.add(b, 'bass808')");
    for (auto* d : session.project().devicesOn ({ Kind::track, 1 }))
        for (auto* id : { &ids::soundId, &ids::soundName, &ids::soundKind }) d->state.removeProperty (*id, nullptr);
    CHECK (sound (1).id == "wavetable/Glass Bell");
    CHECK (sound (1).kind == "keys");
    CHECK (sound (2).id == "bass808");
    CHECK (sound (2).kind == "bass");
}

TEST_CASE_METHOD (Fixture, "a copy of a track follows its sound only if the first one did", "[sounds]")
{
    run ("b = sound.add('Clean 808'); track.copy(b); track.copy(b, name='Bass')");
    run ("sound.use('Glass Bell', on=t3)");
    CHECK (name (3) == "Bass");
    run ("sound.use('Glass Bell', on=t2)");
    CHECK (name (2) == "Bell");
}

TEST_CASE_METHOD (Fixture, "asking for the kinds of a hundred tracks takes no time", "[sounds][kind]")
{
    std::string script;
    for (int i = 0; i < 100; ++i) script += "t = track.add('T'); device.add(t, 'drum')\n";
    run (script);

    // The first question reads the catalog, which happens once.
    const auto first = std::chrono::steady_clock::now();
    CHECK (kind (1) == "drums");
    const std::chrono::duration<double, std::milli> once = std::chrono::steady_clock::now() - first;
    WARN ("the catalog: " << once.count() << " ms");

    int drums = 0;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) for (auto* t : session.project().tracks()) drums += kindOf (session.project(), *t) == TrackKind::drums ? 1 : 0;
    const auto each = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count() / 20;
    CHECK (drums == 2000);
    WARN ("100 tracks: " << each << " ms");
    CHECK (each < 20);                                          // generous, because test machines are busy
}

TEST_CASE_METHOD (Fixture, "a recording that is chosen on the device is the track's sound from then on", "[sounds][sampled]")
{
    if (! library::Catalog::get().find ("gm-basic/Viola")) SKIP ("no sound pack is installed");
    run ("a = track.add('A'); d = device.add(a, 'instrument'); d.sound = 'gm-basic/Viola'");
    CHECK (sound (1).id == "gm-basic/Viola");
    CHECK (sound (1).kind == "strings");
    run ("d1.sound = ''");
    CHECK (sound (1).id == "instrument");
}

TEST_CASE_METHOD (Fixture, "favorites are one list for the library and for commands", "[sounds][kept]")
{
    CHECK (errorFrom ("sound.favorite('Glass Bell')").find ("application") != std::string::npos);

    library::KeptSounds kept;
    kept.setOfUser();
    const auto revision = session.revision();
    run ("sound.favorite('Glass Bell'); sound.favorite('reverb')");
    CHECK (kept.favorites() == std::vector<std::string> { "wavetable/Glass Bell", "reverb" });
    CHECK (get ("sounds(kind=favorites)").find ("\"Glass Bell\"") != std::string::npos);
    CHECK (get ("sounds('glass bell')").find ("(favorite)") != std::string::npos);

    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("no such file.wav");
    CHECK (errorFrom ("sound.favorite('" + file.getFullPathName().toStdString() + "')").find ("there is no file") != std::string::npos);
    kept.setFavorite (file.getFullPathName().toStdString(), true);
    CHECK (get ("sounds(kind=favorites)").find ("no such file.wav") != std::string::npos);

    run ("sound.favorite('Glass Bell', on=off)");
    CHECK_FALSE (kept.isFavorite ("wavetable/Glass Bell"));
    CHECK (session.revision() >= revision);
    kept.read ({});
}

TEST_CASE_METHOD (Fixture, "an 808 among drums leaves them drums, so that a piano goes below them and a snare into them", "[sounds][kind]")
{
    run ("a = sound.add('Clean Kick'); b = sound.add('Clean 808'); g = track.group('Beat', [a, b]); clip.add(g, at=1, len=1bar, notes='Kick: 1 3')");
    CHECK (kind (3) == "drums");
    CHECK (kind (2) == "melodic");
}
