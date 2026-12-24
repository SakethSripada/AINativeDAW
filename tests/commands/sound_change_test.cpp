#include "commands/SessionFixture.h"
#include "commands/TrackSound.h"
#include "model/Patterns.h"
#include "sampled/Packs.h"
#include "sampled/TestSounds.h"

/** What happens to a track that has notes, clips or sends already when its sound changes, and samples as sounds. */
using namespace daw;
using namespace daw::commands;
namespace tones = daw::sampled::test;

namespace
{
/** A session with a kit, a few cymbals and a fiddle, whatever is installed on this machine. */
struct Fixture : test::SessionFixture
{
    tones::Folder folder { "sound-change" };

    Fixture()
    {
        tones::writeTonePack (folder);
        folder.write ("tones/Kit.sfz", kitOf ({ 36, 38, 42, 46, 49 }));
        folder.write ("tones/Small Kit.sfz", kitOf ({ 36, 38, 42, 46 }));
        folder.write ("tones/Cymbals.sfz", kitOf ({ 70, 74 }));
        folder.write ("tones/Fiddle.sfz", "<region> sample=samples/A4.wav lokey=55 hikey=69\n<region> sample=samples/A4.wav lokey=72 hikey=100\n");
        folder.write ("tones/pack.json", R"({ "name": "Tones", "sounds": [ { "name": "Kit", "file": "Kit.sfz", "category": "drums" }, { "name": "Small Kit", "file": "Small Kit.sfz", "category": "drums" },
            { "name": "Cymbals", "file": "Cymbals.sfz", "category": "percussion" }, { "name": "Fiddle", "file": "Fiddle.sfz", "category": "strings" } ] })");
        sampled::setPackFolder (folder.path);
    }

    ~Fixture()                                      { sampled::setPackFolder ({}); }

    static std::string kitOf (std::initializer_list<int> keys, const std::string& samples = "samples/")
    {
        std::string text;
        for (int key : keys) text += "<region> sample=" + samples + "A4.wav key=" + std::to_string (key) + "\n";
        return text;
    }

    std::string wav (const std::string& name)       { return folder.write (name, tones::wav (tones::tone (440, 0.5))).string(); }

    const te::Track& track (int number) const       { return *session.project().track (number); }
    TrackSound sound (int number) const             { return soundOf (session.project(), track (number)).value(); }
    std::string kind (int number) const             { return std::string (nameOf (kindOf (session.project(), track (number)))); }
    std::string name (int number) const             { return session.project().nameOf ({ Kind::track, number }); }

    /** The keys that a track's clips play, one after another. */
    std::vector<int> keys (int number) const
    {
        std::vector<int> found;
        for (auto& n : patterns::notesOn (dynamic_cast<const te::AudioTrack&> (track (number)))) found.push_back (n.pitch);
        return found;
    }

    float peak()
    {
        const auto audio = renderAudio (session.project());
        return audio.getMagnitude (0, audio.getNumSamples());
    }
};

using Keys = std::vector<int>;
}

TEST_CASE_METHOD (Fixture, "the hits of a drum go to the same drum of a kit, and back", "[sounds][render]")
{
    run ("k = sound.add('Clean Kick'); clip.add(k, at=1, len=1bar, notes='1 3')");
    REQUIRE (keys (1) == Keys { 60, 60 });

    const auto done = run ("sound.use('tones/Kit', on=t1)");
    CHECK (keys (1) == Keys { 36, 36 });
    CHECK (Project::rootPitch (track (1)) == 36);
    CHECK (peak() > 0.01f);
    REQUIRE (! done.notices.empty());
    CHECK (contains (done.notices.front(), "t1's hits are on C2 now, the kick of 'Kit'"));

    // Between two kits the key stays, and a drum of its own is at its natural pitch again.
    CHECK (run ("sound.use('tones/Small Kit', on=t1)").notices.empty());
    CHECK (keys (1) == Keys { 36, 36 });
    run ("sound.use('Fat Snare', on=t1)");
    CHECK (keys (1) == Keys { 60, 60 });
    CHECK (Project::rootPitch (track (1)) == 60);

    run ("sound.use('tones/Kit', on=t1)");
    CHECK (keys (1) == Keys { 38, 38 });
    run ("sound.use('Fat Snare', on=t1); sound.use('tones/Cymbals', on=t1)");
    CHECK (keys (1) == Keys { 70, 70 });
    CHECK (peak() > 0.01f);
}

TEST_CASE_METHOD (Fixture, "a drum that somebody tuned stays tuned with another one", "[sounds]")
{
    run ("k = sound.add('Clean Kick'); k.root = C3; clip.add(k, at=1, len=1bar, notes='1 3')");
    CHECK (run ("sound.use('Fat Snare', on=t1)").changes.size() > 0);
    CHECK (keys (1) == Keys { 48, 48 });
}

TEST_CASE_METHOD (Fixture, "a drum in a group finds its key in a kit alone", "[sounds][render]")
{
    run ("k = track.add('Kick'); device.add(k, 'drum', preset='Clean Kick'); b = track.add('808'); device.add(b, 'bass808'); h = track.add('Hat'); device.add(h, 'drum')\n"
         "g = track.group('Beat', [k, b, h]); clip.add(g, at=1, len=1bar, notes='Kick: 1 3\n808: C2@1')");
    run ("sound.use('tones/Kit', on=t1); sound.use('tones/Kit', on=t3)");
    CHECK (keys (1) == Keys { 36, 36 });
    CHECK (keys (2) == Keys { 36 });

    // The row without hits gets them where the kit has a key.
    CHECK (Project::rootPitch (track (3)) == 36);
    run ("notes.add(pat1, 'Hat: 2'); t1.mute = on; t2.mute = on");
    CHECK (peak() > 0.01f);
}

TEST_CASE_METHOD (Fixture, "notes that another sound can't play are named and stay", "[sounds]")
{
    run ("b = sound.add('Pure Sub'); clip.add(b, at=1, len=1bar, notes='C2@1 C4@2 A#4@3')");
    const auto done = run ("sound.use('tones/Fiddle', on=t1)");
    CHECK (keys (1) == Keys { 36, 60, 70 });
    CHECK (std::ranges::any_of (done.notices, [] (auto& n) { return contains (n, "2 of 3 notes on t1 won't be heard, because 'Fiddle' has no sound for them; it plays G3 to E7"); }));

    CHECK (std::ranges::none_of (run ("sound.use('Pure Sub', on=t1)").notices, [] (auto& n) { return contains (n, "won't be heard"); }));
}

TEST_CASE_METHOD (Fixture, "several drums of a kit stay on their keys", "[sounds]")
{
    run ("k = sound.add('tones/Kit'); clip.add(k, at=1, len=1bar, notes='C2@1 D2@2 C#3@3')");
    const auto done = run ("sound.use('tones/Small Kit', on=t1)");
    CHECK (keys (1) == Keys { 36, 38, 49 });
    REQUIRE (done.notices.size() == 1);
    CHECK (contains (done.notices.front(), "1 of 3 notes on t1 won't be heard"));
}

TEST_CASE_METHOD (Fixture, "a sound isn't given to a track that plays something else", "[sounds]")
{
    run ("a = sound.add('Pure Sub'); r = track.add('Echo'); send.add(a, to=r); v = track.add('Vox'); audio.add(v, '" + wav ("loose/Take.wav") + "', at=1)");
    CHECK (contains (errorFrom ("sound.use('Glass Bell', on=t2)"), "t2 only plays what is sent to it"));
    CHECK (contains (errorFrom ("sound.use('Glass Bell', on=t3)"), "t3 holds audio"));
    CHECK (contains (errorFrom ("sound.use('Glass Bell', on=t3)"), "sound.add(\"Glass Bell\")"));
    CHECK (kind (2) == "return");
    CHECK (kind (3) == "audio");
}

TEST_CASE_METHOD (Fixture, "a sample is a sound like any other", "[sounds]")
{
    const auto clap = wav ("Claps/Wide Clap.wav"), other = wav ("loose/Take 3.wav");
    run ("p = sound.add('Glass Bell'); clip.add(p, at=1, len=1bar, notes='1 3')");
    const auto done = run ("sound.use('" + clap + "', on=t1)");
    CHECK (name (1) == "Clap");
    CHECK (std::ranges::any_of (done.notices, [] (auto& n) { return contains (n, "is now called 'Clap'"); }));
    CHECK (sound (1).name == "Wide Clap");
    CHECK (sound (1).kind == "drums");
    CHECK (contains (get ("t1"), "kind=drums sound=\"Wide Clap\""));
    CHECK (peak() > 0.01f);

    // Another one goes into the same sampler, whole and at the pitch of the hits.
    const auto device = Project::numberOf (session.project().devicesOn ({ Kind::track, 1 }).front()->state);
    const auto ref = "d" + std::to_string (device);
    run (ref + ".start = 30; " + ref + ".attack = 20ms; sound.use('" + other + "', on=t1)");
    CHECK (Project::numberOf (session.project().devicesOn ({ Kind::track, 1 }).front()->state) == device);
    CHECK (contains (get (ref + ".start"), "=0%"));
    CHECK (contains (get (ref + ".attack"), "=20ms"));
    CHECK (sound (1).name == "Take 3");
    CHECK (name (1) == "Take 3");                               // its name says nothing else

    run ("a = sound.add('" + other + "'); b = sound.add('" + clap + "', name='Mine')");
    CHECK (name (2) == "Take 3 2");
    CHECK (name (3) == "Mine");

    CHECK (contains (errorFrom ("sound.add('" + (folder.path / "none.wav").string() + "')"), "none.wav"));
    Session::ScriptOptions agent;
    agent.mayUseFile = [] (const juce::File&) { return false; };
    CHECK (contains (errorFrom ("sound.add('" + clap + "')", agent), "agents may not use files there"));
}

TEST_CASE_METHOD (Fixture, "a file that is put into a device is what the track plays", "[sounds][kind]")
{
    run ("s = track.add('S'); d = device.add(s, 'sampler'); d.sample = '" + wav ("Claps/Wide Clap.wav") + "'");
    CHECK (sound (1).name == "Wide Clap");
    CHECK (sound (1).kind == "drums");
    run ("d1.sample = none");
    CHECK (sound (1).id == "sampler");

    wav ("own/A4.wav");
    const auto kit = folder.write ("own/My Kit.sfz", kitOf ({ 36, 38, 42, 46 }, "")).string(), piano = folder.write ("own/Old Piano.sfz", "<region> sample=A4.wav").string();
    run ("f = sound.add('tones/Fiddle')");
    REQUIRE (kind (2) == "melodic");
    run ("d2.file = '" + kit + "'");
    CHECK (sound (2).name == "My Kit");
    CHECK (kind (2) == "drums");
    run ("d2.file = '" + piano + "'");
    CHECK (sound (2).name == "Old Piano");
    CHECK (sound (2).kind == "keys");

    std::string everyKey;
    for (int key = 21; key <= 108; ++key) everyKey += "<region> sample=A4.wav key=" + std::to_string (key) + "\n";
    run ("d2.file = '" + folder.write ("own/Upright.sfz", everyKey).string() + "'");
    CHECK (kind (2) == "melodic");                              // though it has the keys of a kit too
    run ("d2.file = '" + piano + "'");

    // Its own file goes on playing whatever else is chosen, and once it is gone, that does.
    run ("d2.sound = 'tones/Kit'");
    CHECK (sound (2).name == "Old Piano");
    run ("d2.file = none");
    CHECK (sound (2).id == "tones/Kit");
    CHECK (kind (2) == "drums");

    // Nothing of this was remembered in older projects.
    run ("d2.file = '" + piano + "'; d1.sample = '" + wav ("Claps/Big Clap.wav") + "'");
    for (int number : { 1, 2 })
        for (auto* d : session.project().devicesOn ({ Kind::track, number }))
            for (auto* id : { &ids::soundId, &ids::soundName, &ids::soundKind }) d->state.removeProperty (*id, nullptr);
    CHECK (sound (1).name == "Big Clap");
    CHECK (sound (2).name == "Old Piano");
}

TEST_CASE_METHOD (Fixture, "a preset of a sampler is the sound only if it brings the sample", "[sounds]")
{
    run ("s = track.add('S'); d = device.add(s, 'sampler'); d.attack = 5ms; preset.save(d, 'Soft Start')\nc = sound.add('" + wav ("Claps/Wide Clap.wav") + "')");
    run ("preset.load(d2, 'Soft Start')");
    CHECK (sound (2).name == "Wide Clap");
    run ("preset.save(d2, 'My Clap')");
    CHECK (sound (2).name == "My Clap");
    CHECK (sound (2).kind == "drums");
}

TEST_CASE_METHOD (Fixture, "Drums stay Drums while samples are added to them", "[sounds][kind]")
{
    run ("a = sound.add('Clean Kick'); b = sound.add('Fat Snare'); g = track.group('Drums', [a, b]); clip.add(g, at=1, len=2bar, notes='Kick: 1 2 3 4')");
    REQUIRE (kind (3) == "drums");

    SECTION ("one that is called what it is, at any pitch")
    {
        run ("h = track.add('X', in=t3); d = device.add(h, 'sampler'); d.sample = '" + wav ("loose/Wide Clap.wav") + "'");
        CHECK (kind (4) == "drums");
        CHECK (kind (3) == "drums");
        run ("notes.add(pat1, 'X: 2 E4@3')");
        CHECK (kind (4) == "drums");
        CHECK (kind (3) == "drums");
    }

    SECTION ("one that isn't, as soon as it has no melody")
    {
        run ("h = track.add('X', in=t3); d = device.add(h, 'sampler'); d.sample = '" + wav ("loose/Take 3.wav") + "'");
        CHECK (kind (4) == "drums");
        CHECK (kind (3) == "drums");
        run ("notes.add(pat1, 'X: 2')");
        CHECK (kind (3) == "drums");
        run ("notes.add(pat1, 'X: E4@3')");
        CHECK (kind (4) == "melodic");
        CHECK (kind (3) == "group");
    }

    SECTION ("a bass isn't a drum")
    {
        run ("sound.add('" + wav ("loose/Round Bass.wav") + "', in=t3)");
        CHECK (kind (4) == "melodic");
        CHECK (kind (3) == "group");
    }

    SECTION ("an 808 plays melodies, and is written with the beat")
    {
        run ("sound.add('" + wav ("loose/Deep 808.wav") + "', in=t3)");
        CHECK (kind (4) == "melodic");
        CHECK (kind (3) == "drums");
    }

    // By itself, or among others like it, nothing says yet what it is.
    run ("a = sound.add('" + wav ("loose/Take 4.wav") + "'); g = track.group('New', [a])");
    CHECK (std::string (nameOf (kindOf (session.project(), *session.project().tracks().back()))) == "melodic");
}
