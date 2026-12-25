#include "dsp/SyntheticSong.h"
#include "SessionFixture.h"
#include "commands/DeviceCommands.h"
#include "commands/PatternCommands.h"
#include "commands/TrackCommands.h"
#include "devices/Catalog.h"
#include "model/MidiFiles.h"
#include "model/Patterns.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::commands;
using Catch::Approx;

using Fixture = daw::test::SessionFixture;

TEST_CASE_METHOD (Fixture, "a command that fails keeps what could be redone", "[commands]")
{
    run ("track.add('Kick')");
    run ("t1.vol = -6");
    const auto after = state();
    REQUIRE (session.undo());

    REQUIRE_FALSE (session.run ("track.add('Snare'); clip.add('Nothing', at=1)", {}));
    REQUIRE (session.canRedo());
    REQUIRE (session.redo());
    CHECK (state() == after);
}

TEST_CASE_METHOD (Fixture, "one script builds a beat as one undo step", "[commands]")
{
    const auto empty = state();
    const auto outcome = run ("k = track.add('Kick'); h = track.add('Hat'); b = track.add('808')\n"
                              "g = track.group('Drums', [k, h, b])\n"
                              "b.root = F#1\n"
                              "k.vol = -4dB\n"
                              "c = clip.add(g, at=1, len=4bar, notes='Kick: 1 2.75 | 1 2.5; Hat(v90): 1..4.5/.5 | %; 808: 1:2 >A1@2.5:.5')\n"
                              "clip.copy(c, to=5)", { "Beat", "agent" });

    CHECK (contains (outcome.toString(), "k=t1"));
    CHECK (get ("t1.vol") == "t1.vol=-4dB");
    CHECK (get ("pat1.notes") == "Kick: 1 2.75 | 1 2.5\nHat(v90): 1..4.5/.5 | %\n808: F#1@1:2 >A1@2.5:.5");

    // Two clips of four bars, each looping two bars: (4 kicks + 16 hats + 2 bass) x 4.
    const auto events = render (session.project());
    CHECK (events.size() == 88);
    CHECK (events.front().seconds == Approx (0.0).margin (0.001));

    REQUIRE (session.undo ("agent"));
    CHECK (session.project().tracks().empty());
    CHECK (session.stepsSince (0).size() == 2);
    REQUIRE (session.redo ("agent"));
    CHECK (get ("t1.vol") == "t1.vol=-4dB");
    CHECK (get ("pat1.notes(bars=2)") == "Kick: 1 2.5\nHat(v90): 1..4.5/.5");
}

TEST_CASE_METHOD (Fixture, "every documented example works and undoes completely", "[commands]")
{
    const auto samples = juce::File::createTempFile ("samples");
    REQUIRE (samples.createDirectory());
    daw::test::writeConstant (samples.getChildFile ("break 120bpm.wav"), 0.5f, 88200);
    const auto song = daw::dsp::test::SyntheticSong::make ({ .bars = 4 });
    daw::test::writeAudio (samples.getChildFile ("song.wav"), song.audio);
    std::vector<float> tone (44100);
    for (std::size_t i = 0; i < tone.size(); ++i) tone[i] = 0.5f * std::sin ((float) i * 220.0f * juce::MathConstants<float>::twoPi / 44100.0f);
    daw::test::writeAudio (samples.getChildFile ("tone.wav"), tone);
    REQUIRE (midifiles::write (samples.getChildFile ("verse.mid"), { { { "Keys", { {} } } }, {}, {}, 960 }));

    for (auto& command : Registry::get().commands())
    {
        INFO (command.id);
        if (command.id == "sound.list" || command.id == "sound.import") continue;        // they read and write sound packs, not the project; sounds_test.cpp has them
        if (command.id == "sound.favorite") continue;       // about the user, not the project; sound_use_test.cpp has it
        if (command.id.starts_with ("plugin.")) continue;    // about the computer, not the project; library_test.cpp has them
        if (command.id == "device.output") continue;    // needs a plugin that has several; clap_test.cpp has it
        Session fresh (newProject());
        fresh.project().edit().flushState();                    // as some take a state, in which the engine leaves notes of its own
        const auto before = saved (fresh.project());
        const auto outcome = fresh.run (juce::String (command.example).replace ("/samples", samples.getFullPathName()).toStdString(), {});
        if (! outcome) FAIL (outcome.error().message);
        CHECK (command.example.find (command.id + "(") != std::string::npos);
        CHECK (! outcome->changes.empty());
        const auto after = saved (fresh.project());

        REQUIRE (fresh.undo());
        CHECK (firstDifference (saved (fresh.project()), before) == "");
        REQUIRE (fresh.redo());
        CHECK (firstDifference (saved (fresh.project()), after) == "");
    }

    samples.deleteRecursively();
}

TEST_CASE_METHOD (Fixture, "every property takes its limits, reads back and undoes", "[commands]")
{
    run ("k = track.add('Kick'); c = clip.add(k, at=1, notes='1 3')");
    std::vector<std::pair<Ref, PropertyInfo>> properties;

    for (auto& p : Registry::get().properties())
        properties.emplace_back (Ref { p.kind, p.kind == Kind::song || p.kind == Kind::master ? 0 : 1 }, p);

    int numDevices = 0;

    for (auto& type : devices::catalog())
    {
        run ("d = device.add(t1, '" + std::string (type.id) + "')");
        const Ref device { Kind::device, ++numDevices };
        for (auto& p : parameterProperties (*session.project().device (numDevices))) properties.emplace_back (device, p);
    }

    for (auto& [ref, p] : properties)
    {
        if (! p.set || p.type == PropertyInfo::Type::text || p.type == PropertyInfo::Type::object) continue;
        INFO (ref.toString() << "." << p.name);
        const auto original = p.get (session.project(), ref);

        const auto values = p.type == PropertyInfo::Type::toggle ? std::vector<std::string> { "on", "off" }
                          : p.type == PropertyInfo::Type::choice ? p.choices
                                                                 : std::vector { printNumber (p.min, p.unit), printNumber (p.max, p.unit) };
        for (auto& value : values)
        {
            if (p.get (session.project(), ref) == value) continue;
            const auto before = p.get (session.project(), ref);
            REQUIRE (session.setProperty (ref, p.name, value));
            CHECK (p.get (session.project(), ref) == value);
            REQUIRE (session.undo());
            CHECK (p.get (session.project(), ref) == before);
            REQUIRE (session.redo());
        }

        if (p.type == PropertyInfo::Type::number) CHECK (! session.setProperty (ref, p.name, printNumber (p.max + 1, p.unit)));
        REQUIRE (session.setProperty (ref, p.name, original));
    }
}

TEST_CASE_METHOD (Fixture, "a script that fails leaves no trace", "[commands]")
{
    run ("k = track.add('Kick'); clip.add(k, at=1, notes='1 3')");
    const int revision = session.revision();

    CHECK (contains (errorFrom ("h = track.add('Hat')\nt1.vol = -10\nclip.add(h, at=1, notes='1 7')"), "line 3: clip.add: bar 1 '7'"));
    CHECK (contains (errorFrom ("t1.vol = 40"), "outside -100..6dB"));
    CHECK (contains (errorFrom ("trak.add('Hat')"), "Did you mean track.add"));
    CHECK (contains (errorFrom ("track.add('Hat', color=red)"), "it takes name, in, after"));
    CHECK (contains (errorFrom ("t9.vol = -3\nt1.volume = -3"), "line 2"));
    CHECK (contains (errorFrom ("t1.vol = 3ms"), "not a number in dB"));
    CHECK (session.revision() == revision);
}

TEST_CASE_METHOD (Fixture, "checking a script changes nothing", "[commands]")
{
    run ("k = track.add('Kick')");
    const auto before = state();
    Session::ScriptOptions options;
    options.mode = Session::Mode::check;
    const auto outcome = run ("h = track.add('Hat'); clip.add(h, at=1, notes='1 3')", options);
    CHECK (outcome.changes.size() == 3);
    CHECK (outcome.revision == session.revision());
    CHECK (state() == before);
}

TEST_CASE_METHOD (Fixture, "agents can't overwrite or undo the user's work unnoticed", "[commands]")
{
    run ("track.add('Kick'); track.add('Hat')", { "Tracks", "agent" });
    const int read = session.revision();
    REQUIRE (session.setProperty ({ Kind::track, 1 }, "vol", "-6"));

    CHECK (contains (errorFrom ("t1.vol = -3", { "Louder", "agent", Session::Mode::apply, read }), "user changed this in r2"));
    CHECK (contains (session.undo ("agent").error().message, "made by user"));
    run ("t2.vol = -3", { "Louder", "agent", Session::Mode::apply, read });
    CHECK (contains (*commands::read (session, "", { read }), "t1.vol 0dB > -6dB"));
}

TEST_CASE_METHOD (Fixture, "refs are never reused", "[commands]")
{
    run ("track.add('Kick')");
    REQUIRE (session.undo());
    run ("track.add('Hat')");
    CHECK (get ("Hat.vol") == "t2.vol=0dB");
    CHECK (contains (errorFrom ("t1.vol = -3"), "no t1"));
}

TEST_CASE_METHOD (Fixture, "clips that share a pattern are edited knowingly", "[commands]")
{
    run ("k = track.add('Kick'); c = clip.add(k, at=1, notes='1 3'); clip.copy(c, to=2, times=2)");
    CHECK (contains (errorFrom ("notes.add(c1, '4')"), "shares pat1 with 2 other clips"));

    run ("notes.add(pat1, '4')");
    CHECK (render (session.project()).size() == 9);
    run ("clip.unique(c2); notes.set(c2, '-')");
    CHECK (render (session.project()).size() == 6);
    run ("d = clip.split(c1, at=1.3)");
    CHECK (render (session.project()).size() == 6);
    CHECK (get ("clips(start<2)") == "c1 1..1.3 pat1\nc4 1.3..2 pat1 offset=2");
}

TEST_CASE_METHOD (Fixture, "notes change by condition", "[commands]")
{
    run ("k = track.add('Kick'); h = track.add('Hat'); g = track.group('Drums', [k, h])\n"
         "p = pattern.add(g, notes='Kick: 1 3; Hat: 1..4.5/.5')\n"
         "notes.map(p, where='Hat, beat>=3', vel='*.5', shift=.05)\n"
         "notes.delete(p, where='Kick, beat=3')");
    CHECK (get ("pat1.notes") == "Kick: 1\nHat: 1..2.5/.5 3.05..4.55/.5v50");
    CHECK (contains (errorFrom ("notes.delete(pat1, where='Snare')"), "neither a track here"));
}

TEST_CASE_METHOD (Fixture, "copying a track separates its patterns", "[commands]")
{
    run ("k = track.add('Kick'); g = track.group('Drums', [k]); clip.add(g, at=1, notes='Kick: 1 3'); clip.add(k, at=2, notes='2')\n"
         "track.copy(g)");
    CHECK (render (session.project()).size() == 6);
    run ("notes.set(pat3, 'Kick: -')");
    CHECK (render (session.project()).size() == 4);
    run ("track.delete(t2)");
    CHECK (render (session.project()).size() == 1);
    REQUIRE (session.undo());
    CHECK (render (session.project()).size() == 4);
}

TEST_CASE_METHOD (Fixture, "the interface runs the same commands with typed arguments", "[commands]")
{
    const auto track = session.perform<TrackAdd> ({ "Kick", {}, {} });
    REQUIRE (track);
    const auto clip = session.perform<ClipAdd> ({ *track, {}, {}, Notes { "1 3" }, {} });
    REQUIRE (clip);
    CHECK (session.project().exists (*clip));
    CHECK (session.revision() == 2);
}

TEST_CASE_METHOD (Fixture, "a key that isn't one is refused, and the song keeps its own", "[commands]")
{
    run ("song.key = Am");
    for (auto* wrong : { "banana", "J minor", "C something" })
        CHECK (contains (errorFrom ("song.key = '" + std::string (wrong) + "'"), "is not a key; write C, F#m"));
    CHECK (get ("song.key") == "song.key=Am");

    run ("song.key = none");
    CHECK (session.project().edit().state.getChildWithName (ids::project)[ids::key].toString().isEmpty());
    for (auto* key : { "Bb minor", "D dorian", "C", "" })
    {
        run ("song.key = '" + std::string (key) + "'");
        CHECK (session.project().edit().state.getChildWithName (ids::project)[ids::key].toString() == key);
    }
}

TEST_CASE_METHOD (Fixture, "a step says that a value was set or something was renamed", "[commands]")
{
    run ("track.add('Kick')");
    REQUIRE (session.setProperty ({ Kind::track, 1 }, "name", "Boom"));
    CHECK (session.undoableSteps().back().label == "Rename");
    REQUIRE (session.setProperty ({ Kind::track, 1 }, "vol", "-6"));
    CHECK (session.undoableSteps().back().label == "Set vol");
}

TEST_CASE_METHOD (Fixture, "tempo changes keep clips on their beats", "[commands]")
{
    run ("song.tempo = 140; k = track.add('Kick'); clip.add(k, at=3, notes='1 3')");
    run ("song.tempo = 90");
    CHECK (get ("c1.start") == "c1.start=3");
    CHECK (render (session.project()).front().seconds == Approx (8 * 60.0 / 90.0).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "devices are built into chains and keep their settings", "[commands]")
{
    run ("k = track.add('Kick'); g = track.group('Drums', [k])\n"
         "a = device.add(k, 'utility'); a.gain = -6dB; a.channels = swap; a.bassFreq = .2kHz\n"
         "b = device.copy(a); device.add(master, 'utility')\n"
         "device.move(a, after=b); device.copy(a, on=g)");

    CHECK (contains (get ("t1"), "| d2 Utility > d1 Utility"));
    CHECK (get ("d4") == "d4 utility on=t2 gain=-6dB bassFreq=200Hz channels=Swap (6 more at default)");
    CHECK (get ("devices(gain<-3)").find ("d2") != std::string::npos);

    CHECK (contains (errorFrom ("d1.gian = 3"), "Did you mean gain"));
    CHECK (contains (errorFrom ("d1.channels = middle"), "Stereo, Left, Right, Swap, Mono"));
    CHECK (contains (errorFrom ("d1.gain = 40"), "outside"));
    CHECK (contains (errorFrom ("device.add(t1, 'utilty')"), "there is no plugin 'utilty' installed"));
    CHECK (contains (help ("808"), "glide"));
    CHECK (contains (errorFrom ("d1.sidechain = t1"), "no sidechain input"));

    const auto before = state();
    run ("d1.gain = 3; device.delete([d1, d2]); track.copy(t1)");
    REQUIRE (session.undo());
    CHECK (state() == before);
    CHECK (get ("d1.gain") == "d1.gain=-6dB");
}

TEST_CASE_METHOD (Fixture, "a sampler plays its file", "[commands]")
{
    juce::TemporaryFile file (".wav");
    test::writeConstant (file.getFile(), 0.5f, 4410);
    const auto path = file.getFile().getFullPathName().toStdString();
    run ("k = track.add('Kick'); s = device.add(k, 'sampler'); s.velocity = 0%; s.sample = '" + path + "'; clip.add(k, at=1.2, len=1, notes='1')");
    CHECK (contains (get ("d1"), "sample=\""));

    const auto audio = renderAudio (session.project());
    REQUIRE (audio.getNumSamples() >= 44100 / 2 + 3000);
    CHECK (audio.getMagnitude (0, 44100 / 2 - 10) == 0.0f);         // one beat of silence at 120 bpm
    CHECK (audio.getSample (0, 44100 / 2 + 2000) == Approx (0.5f).margin (0.01));

    REQUIRE (session.undo());
    CHECK (contains (errorFrom ("k = track.add('K'); s = device.add(k, 'sampler'); s.sample = '/no/such.wav'"), "there is no file"));
}

TEST_CASE_METHOD (Fixture, "a closed hat cuts off an open one on another track", "[commands]")
{
    // At 120 bpm a beat is 22050 samples. The open hat rings on past the closed one unless it's choked.
    run ("h = track.add('Hat closed'); o = track.add('Hat open')\n"
         "a = device.add(h, 'utility'); b = device.add(o, 'drum'); b.model = 'Open hat'; b.length = 1000%\n"
         "clip.add(h, at=1, len=2bar, notes='2 3'); clip.add(o, at=1, len=2bar, notes='1 3')");
    const auto levelAt = [&] (double beat) { return renderAudio (session.project()).getMagnitude ((int) (beat * 22050) + 300, 400); };
    CHECK (levelAt (1) > 0.01f);

    run ("t2.choke = t1");
    CHECK (get ("t2.choke") == "t2.choke=t1");
    CHECK (levelAt (0.9) > 0.01f);
    CHECK (levelAt (1) < 0.0001f);
    CHECK (levelAt (2) > 0.01f);            // both play here, so the open one stays
    CHECK (levelAt (4.9) > 0.01f);          // and so on in the second pass of the pattern
    CHECK (levelAt (5) < 0.0001f);

    run ("clip.trim(c1, end=2)");
    CHECK (levelAt (5) > 0.01f);

    run ("g = track.group('Hats', [t1, t2]); track.copy(g)");
    CHECK (contains (get ("t2"), "choke=t1"));
    CHECK (contains (get ("t6"), "choke=t5"));
    CHECK (contains (errorFrom ("t1.choke = t3"), "not a track with notes"));
    CHECK (contains (errorFrom ("t1.choke = t1"), "can't choke itself"));
    run ("t2.choke = none");
    CHECK (levelAt (1) > 0.01f);
}

TEST_CASE_METHOD (Fixture, "an 808 line renders", "[commands]")
{
    run ("b = track.add('808'); b.root = F1; device.add(b, '808'); clip.add(b, at=1, len=1bar, notes='1:2 >A1@2:.5 3:1')");
    const auto audio = renderAudio (session.project());
    CHECK (audio.getMagnitude (0, audio.getNumSamples()) > 0.1f);
    CHECK (audio.getMagnitude (0, audio.getNumSamples()) < 1.5f);
}

TEST_CASE_METHOD (Fixture, "a compressor ducks to its sidechain", "[commands]")
{
    juce::TemporaryFile file (".wav");
    test::writeConstant (file.getFile(), 0.5f, 4 * 44100);
    const auto path = file.getFile().getFullPathName().toStdString();

    // The kick is panned hard left, so the right side holds only the bass.
    run ("kick = track.add('Kick'); bass = track.add('Bass')\n"
         "s = device.add(kick, 'sampler'); s.sample = '" + path + "'; u = device.add(kick, 'utility')\n"
         "b = device.add(bass, 'sampler'); b.velocity = 0%; b.sample = '" + path + "'\n"
         "clip.add(bass, at=1, len=1bar, notes='1:4'); clip.add(kick, at=1.3, len=2, notes='1:1')\n"
         "c = device.add(bass, 'compressor'); c.attack = 1ms; c.release = 50ms; c.threshold = -40dB; c.ratio = 100; c.sidechain = kick\n"
         "kick.pan = -100");

    const auto audio = renderAudio (session.project());
    CHECK (audio.getSample (1, 30000) == Approx (0.5f).margin (0.02));
    CHECK (std::abs (audio.getSample (1, 60000)) < 0.1f);
}

TEST_CASE_METHOD (Fixture, "switching a device off leaves the sound alone", "[commands]")
{
    juce::TemporaryFile file (".wav");
    test::writeConstant (file.getFile(), 0.5f, 4 * 44100);
    run ("k = track.add('Kick'); s = device.add(k, 'sampler'); s.velocity = 0%; s.sample = '" + file.getFile().getFullPathName().toStdString() + "'\n"
         "f = device.add(k, 'saturator'); f.output = -20dB; clip.add(k, at=1, len=1bar, notes='1:4')");
    CHECK (std::abs (renderAudio (session.project()).getSample (0, 40000)) < 0.1f);

    run ("d2.active = off");
    CHECK (renderAudio (session.project()).getSample (0, 40000) == Approx (0.5f).margin (0.01));
    CHECK (! contains (help ("saturator"), "bypass"));
    REQUIRE (session.undo());
    CHECK (get ("d2.active") == "d2.active=on");
}

TEST_CASE_METHOD (Fixture, "notes pick a time gate pattern only when asked to", "[commands]")
{
    juce::TemporaryFile file (".wav");
    test::writeConstant (file.getFile(), 0.5f, 4 * 44100);
    run ("k = track.add('Kick'); s = device.add(k, 'sampler'); s.velocity = 0%; s.sample = '" + file.getFile().getFullPathName().toStdString() + "'\n"
         "g = device.add(k, 'timegate'); clip.add(k, at=1, len=1bar, notes='F2@1:4')");

    const auto difference = [&] (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        float most = 0;
        for (int i = 0; i < std::min (a.getNumSamples(), b.getNumSamples()); ++i) most = std::max (most, std::abs (a.getSample (0, i) - b.getSample (0, i)));
        return most;
    };

    const auto first = renderAudio (session.project());
    run ("d2.pattern = 6");
    const auto sixth = renderAudio (session.project());
    REQUIRE (difference (first, sixth) > 0.1f);

    run ("d2.pattern = 1; d2.noteControl = on");
    const auto picked = renderAudio (session.project());
    CHECK (difference (first, picked) > 0.1f);
}
