#include "EngineFixture.h"
#include "commands/Query.h"
#include "engine/Export.h"
#include "engine/ProjectFile.h"
#include "plugins/PluginLibrary.h"
#include "plugins/PluginPresets.h"
#include "PendingMessages.h"
#include <catch2/catch_approx.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>
#include <thread>

using namespace daw;
using Catch::Approx;
using Catch::Matchers::ContainsSubstring;

/** The plugins in test_clap/TestClap.cpp answer with plain numbers. */
namespace
{
struct Fixture : test::EngineFixture
{
    commands::Session session { newProject() };

    Fixture()
    {
        auto& library = plugins::PluginLibrary::of (*engine);
        library.forgetAll();
        const auto found = library.scanNow ({ juce::FileSearchPath (juce::File (DAW_TEST_CLAP).getParentDirectory().getFullPathName()), false });
        INFO (found.toString());
        for (auto& b : library.blocked()) UNSCOPED_INFO (b.name << ": " << b.explanation());
        REQUIRE (library.installed().size() == 2);
    }

    std::string read (const std::string& query, const commands::Session* s = nullptr)
    {
        const auto text = commands::read (s != nullptr ? *s : session, query);
        return text ? text->substr (text->find ('\n') + 1) : "error: " + text.error().message;
    }

    void run (const std::string& script)
    {
        const auto outcome = session.run (script, {});
        if (! outcome) FAIL (outcome.error().message);
    }

    std::string errorFrom (const std::string& script)
    {
        const auto outcome = session.run (script, {});
        return outcome ? "no error" : outcome.error().message;
    }

    /** One value a second into the song, on the left. */
    float valueAt (double seconds, const te::Edit* = nullptr)
    {
        const auto audio = renderAudio (session.project(), { .bitDepth = 32 });
        return audio.getSample (0, (int) (seconds * 44100));
    }
};
}

TEST_CASE_METHOD (Fixture, "a CLAP instrument plays notes, takes values and is automated", "[plugins][clap]")
{
    run ("k = track.add('Keys'); device.add(k, 'Test Tone'); clip.add(k, at=1, len=1bar, notes='C4@1:2 E4@2:1')");
    CHECK (valueAt (0.25) == Approx (0.1f).margin (0.001));
    CHECK (valueAt (0.75) == Approx (0.2f).margin (0.001));
    CHECK (valueAt (1.5) == Approx (0.0f).margin (0.001));

    run ("d1.Level = 150%");
    CHECK (read ("d1.Level") == "d1.Level=\"150 %\"");
    CHECK (valueAt (0.25) == Approx (0.15f).margin (0.001));
    run ("d1.shape = saw");
    CHECK (read ("d1.Shape") == "d1.Shape=Saw");
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    CHECK (valueAt (0.25) == Approx (0.1f).margin (0.001));

    run ("automation.set(d1.Level, '1=\"0 %\"_ 1.2=\"200 %\"')");
    CHECK (valueAt (0.25) == Approx (0.0f).margin (0.001));
    CHECK (valueAt (0.55) == Approx (0.4f).margin (0.001));

    // The names of plugins' parameters can have spaces.
    run ("device.add(t1, 'Test Echo')");
    run ("automation.set(d2.'Next secret', '1=\"0 %\"'); m = mod.add(t1, macro); mod.route(m, d2.'Next secret', 10%)");
    CHECK_THAT (read ("d2.'Next secret'.automation"), ContainsSubstring ("0 %"));
}

TEST_CASE_METHOD (Fixture, "a CLAP effect reports its delay, knows where it is, and can be switched off", "[plugins][clap]")
{
    juce::TemporaryFile file (".wav");
    test::writeConstant (file.getFile(), 0.5f, 88200);
    run ("a = track.add('Audio'); audio.add(a, '" + file.getFile().getFullPathName().toStdString() + "', at=1); e = device.add(a, 'Test Echo'); e.Level = 50%");

    // The engine makes up for the 64 samples.
    const auto audio = renderAudio (session.project(), { .bitDepth = 32 });
    int first = 0;
    while (first < audio.getNumSamples() && std::abs (audio.getSample (0, first)) < 0.01f) ++first;
    CHECK (first < 8);
    CHECK (audio.getSample (0, 22050) == Approx (0.25f).margin (0.001));

    run ("d1.active = off");
    CHECK (valueAt (0.5) == Approx (0.5f).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "a CLAP plugin listens to another track", "[plugins][clap]")
{
    juce::TemporaryFile quiet (".wav"), loud (".wav");
    test::writeConstant (quiet.getFile(), 0.125f, 88200);
    test::writeConstant (loud.getFile(), 0.25f, 88200);
    run ("a = track.add('A'); audio.add(a, '" + quiet.getFile().getFullPathName().toStdString() + "', at=1); device.add(a, 'Test Echo')\n"
         "b = track.add('B'); audio.add(b, '" + loud.getFile().getFullPathName().toStdString() + "', at=1)");
    CHECK (valueAt (0.5) == Approx (0.375f).margin (0.001));
    run ("d1.sidechain = B");
    CHECK (valueAt (0.5) == Approx (0.625f).margin (0.001));
    REQUIRE (session.undo());
    CHECK (valueAt (0.5) == Approx (0.375f).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "an output of a plugin gets a track of its own", "[plugins][clap][outputs]")
{
    run ("k = track.add('Keys'); device.add(k, 'Test Tone'); clip.add(k, at=1, len=1bar, notes='C3@1:4')");
    CHECK_THAT (read ("d1"), ContainsSubstring ("outputs=1 Main, 2 Low"));
    CHECK (valueAt (0.5) == Approx (0.1f).margin (0.001));

    const auto revision = session.revision();
    run ("low = device.output(d1, 'low'); low.vol = 0dB");
    CHECK (session.revision() == revision + 1);
    CHECK_THAT (read ("tracks"), ContainsSubstring ("t2 \"Low\"") && ContainsSubstring ("output=d1:2"));
    CHECK_THAT (read ("d1"), ContainsSubstring ("2 Low on t2"));
    CHECK (valueAt (0.5) == Approx (0.2f).margin (0.001));

    SECTION ("which has a fader and devices")
    {
        run ("t2.vol = -100dB");
        CHECK (valueAt (0.5) == Approx (0.1f).margin (0.001));
        REQUIRE (session.undo());
        run ("t1.vol = -100dB");
        CHECK (valueAt (0.5) == Approx (0.1f).margin (0.001));
        run ("u = device.add(t2, 'Test Echo'); u.Level = 50%");
        CHECK (valueAt (0.5) == Approx (0.05f).margin (0.001));
    }

    SECTION ("which plays alone and is exported alone")
    {
        run ("t2.solo = on");
        CHECK (valueAt (0.5) == Approx (0.1f).margin (0.001));
        REQUIRE (session.undo());
        run ("t1.mute = on");
        CHECK (valueAt (0.5) == Approx (0.1f).margin (0.001));
        run ("t2.solo = on");

        juce::TemporaryFile file (".wav");
        ExportOptions options;
        options.file = file.getFile();
        options.files = ExportOptions::Files::tracks;
        auto job = Export::create (session.project(), options);
        REQUIRE (job);
        REQUIRE ((*job)->renderNow());
        REQUIRE ((*job)->files().size() == 1);
        (*job)->files().front().getParentDirectory().deleteRecursively();
    }

    SECTION ("which survives saving, and goes with undo")
    {
        juce::TemporaryFile file (projectfile::extension);
        REQUIRE (projectfile::save (session.project(), file.getFile()));
        auto opened = projectfile::open (*engine, file.getFile());
        REQUIRE (opened);
        CHECK (renderAudio (**opened, { .bitDepth = 32 }).getSample (0, 22050) == Approx (0.2f).margin (0.001));
        REQUIRE (session.undo());
        CHECK (read ("tracks").find ("t2") == std::string::npos);
        CHECK (valueAt (0.5) == Approx (0.1f).margin (0.001));
    }

    SECTION ("and mistakes are explained")
    {
        CHECK_THAT (errorFrom ("device.output(d1, 'high')"), ContainsSubstring ("no output 'high'"));
        CHECK_THAT (errorFrom ("device.output(d1, '5')"), ContainsSubstring ("outputs 1 to 2"));
        CHECK_THAT (errorFrom ("device.output(d1, '2', on=t1)"), ContainsSubstring ("feedback loop"));
        run ("t2.output = none");
        CHECK (valueAt (0.5) == Approx (0.1f).margin (0.001));
    }
}

TEST_CASE_METHOD (Fixture, "outputs are copied with their plugin, and make no loop behind its back", "[plugins][clap][outputs]")
{
    run ("k = track.add('Keys'); d = device.add(k, 'Test Tone'); low = device.output(d, 'Low'); track.group('Kit', [k, low])");

    SECTION ("the copy of a group plays its own plugin")
    {
        run ("track.copy(t3)");
        CHECK_THAT (read ("tracks"), ContainsSubstring ("output=d1:2") && ContainsSubstring ("output=d2:2"));
    }

    SECTION ("a plugin that is missing is still part of the way that the sound takes")
    {
        juce::TemporaryFile file (projectfile::extension);
        REQUIRE (projectfile::save (session.project(), file.getFile()));
        plugins::PluginLibrary::of (*engine).refuse (*plugins::PluginLibrary::of (*engine).find ("Test Tone"));
        auto opened = projectfile::open (*engine, file.getFile());
        REQUIRE (opened);
        commands::Session without (std::move (*opened));
        const auto looped = without.run ("send.add(t2, to=t1)", {});
        REQUIRE_FALSE (looped);
        CHECK_THAT (looped.error().message, ContainsSubstring ("feedback loop"));
    }
}

TEST_CASE_METHOD (Fixture, "presets are kept by maker and name, and mistakes are explained", "[plugins][clap][presets]")
{
    run ("k = track.add('Keys'); d = device.add(k, 'Test Echo'); d.Level = 30%");
    auto& plugin = dynamic_cast<te::ExternalPlugin&> (*session.project().device (1));

    // A plugin can leave out its maker, or call itself anything.
    plugin.desc.manufacturerName = "";
    plugin.desc.name = "../../Elsewhere";
    const auto root = engine->getPropertyStorage().getPropertiesFile().getFile().getSiblingFile ("Plugin presets");
    run ("plugin.savePreset(d1, 'Quiet')");
    const auto saved = root.findChildFiles (juce::File::findFiles, true, "Quiet.pluginpreset");
    REQUIRE (saved.size() == 1);

    run ("d1.Level = 80%; plugin.preset(d1, 'quiet')");
    CHECK (read ("d1.Level") == "d1.Level=\"30 %\"");

    REQUIRE (saved[0].replaceWithText ("xx"));
    CHECK_THAT (errorFrom ("plugin.preset(d1, 'quiet')"), ContainsSubstring ("may be damaged"));
    CHECK_THAT (errorFrom ("plugin.savePreset(d1, 'A/B')"), ContainsSubstring ("can't be the name of a file"));
    CHECK_THAT (errorFrom ("plugin.savePreset(d1, '~x')"), ContainsSubstring ("can't be the name of a file"));
    saved[0].getParentDirectory().getParentDirectory().deleteRecursively();
}

TEST_CASE ("programs without a name of their own aren't offered as presets", "[plugins][presets]")
{
    for (auto* name : { "Program 0", "Program 127", "program #3", "Preset: 4", "12", "", " " }) { INFO (name); CHECK_FALSE (plugins::saysWhatItIs (name)); }
    for (auto* name : { "Warm Pad", "Zero", "Bass 12", "Default", "80s Lead" }) { INFO (name); CHECK (plugins::saysWhatItIs (name)); }
}

TEST_CASE_METHOD (Fixture, "what a CLAP plugin saves comes back, also what no parameter shows", "[plugins][clap]")
{
    run ("k = track.add('Keys'); e = device.add(k, 'Test Echo'); e.Level = 30%; e.'Next secret' = '100 %'");
    const auto secretOf = [] (const Project& project)
    {
        project.edit().flushState();
        juce::MemoryBlock state;
        state.fromBase64Encoding (project.device (1)->state[te::IDs::state].toString());
        REQUIRE (state.getSize() == 32);
        int secret = 0;
        state.copyTo (&secret, 24, sizeof (secret));
        return secret;
    };

    CHECK (secretOf (session.project()) == 1);
    juce::TemporaryFile file (projectfile::extension);
    REQUIRE (projectfile::save (session.project(), file.getFile()));
    auto opened = projectfile::open (*engine, file.getFile());
    REQUIRE (opened);
    CHECK (secretOf (**opened) == 1);
    const commands::Session loaded (std::move (*opened));
    CHECK (read ("d1.Level", &loaded) == "d1.Level=\"30 %\"");
}

TEST_CASE_METHOD (Fixture, "slides and fine tuning reach a plugin that listens to each note", "[plugins][clap][mpe]")
{
    run ("k = track.add('Keys'); device.add(k, 'Test Tone'); clip.add(k, at=1, len=1bar, notes='C4@1:3 >E4@2:.5')");
    CHECK (valueAt (0.9) == Approx (0.1f).margin (0.001));

    // Each semitone adds 0.01.
    run ("d1.mpe = on");
    CHECK (valueAt (0.25) == Approx (0.1f).margin (0.001));
    CHECK (valueAt (0.625) == Approx (0.12f).margin (0.003));
    CHECK (valueAt (0.9) == Approx (0.14f).margin (0.001));
    CHECK_THAT (read ("d1"), ContainsSubstring ("mpe=on"));
    CHECK_THAT (errorFrom ("e = device.add(t1, 'Test Echo'); e.mpe = on"), ContainsSubstring ("only devices that play notes"));
}

TEST_CASE_METHOD (Fixture, "parameters that a plugin gets later can be used", "[plugins][clap]")
{
    run ("k = track.add('Keys'); device.add(k, 'Test Tone')");
    CHECK_THAT (errorFrom ("d1.width = 50%"), ContainsSubstring ("no parameter 'width'"));
    run ("d1.shape = square; automation.set(d1.Level, '1=\"50 %\" 3=\"100 %\"')");
    REQUIRE (test::handleMessagesUntil ([&] { return read ("d1.width").starts_with ("d1.width"); }));
    run ("d1.width = 50%");
    CHECK (read ("d1.width") == "d1.width=\"50 %\"");
    CHECK_THAT (read ("d1.Level.automation"), ContainsSubstring ("50 %"));
}

TEST_CASE_METHOD (Fixture, "a plugin's parameters are never replaced while sound is worked out", "[plugins][clap]")
{
    run ("k = track.add('Keys'); device.add(k, 'Test Tone')");
    auto& instance = *dynamic_cast<te::ExternalPlugin&> (*session.project().device (1)).getAudioPluginInstance();
    CHECK (instance.getParameters().size() == 2);

    // Stands in for a long block, in which automation sets the parameters.
    std::atomic<bool> hasBegun { false };
    std::atomic<int> atTheEnd { 0 };
    std::thread audio ([&]
    {
        const juce::ScopedLock block (engine->getDeviceManager().deviceManager.getAudioCallbackLock());
        hasBegun = true;
        juce::Thread::sleep (500);
        atTheEnd = instance.getParameters().size();
    });

    while (! hasBegun) juce::Thread::sleep (1);
    run ("d1.shape = square");
    CHECK (test::handleMessagesUntil ([&] { return instance.getParameters().size() == 3; }));
    audio.join();
    CHECK (atTheEnd == 2);
}

TEST_CASE_METHOD (Fixture, "notes of blocks that had to be left out come later and in order, and an export leaves none out", "[plugins][clap]")
{
    juce::String error;
    const auto instance = engine->getPluginManager().createPluginInstance (*plugins::PluginLibrary::of (*engine).find ("Test Tone"), 44100, 512, error);
    REQUIRE (instance != nullptr);
    instance->prepareToPlay (44100, 512);

    const auto play = [&] (juce::MidiMessage message, int at)
    {
        juce::AudioBuffer<float> audio (4, 512);
        juce::MidiBuffer notes;
        audio.clear();
        if (at >= 0) notes.addEvent (message, at);
        instance->processBlock (audio, notes);
        return audio.getSample (0, 511);
    };

    std::atomic<bool> isHeld { false }, shouldLetGo { false };
    const auto hold = [&]
    {
        const juce::ScopedLock busy (instance->getCallbackLock());
        isHeld = true;
        while (! shouldLetGo) juce::Thread::sleep (1);
    };

    std::thread other (hold);
    while (! isHeld) juce::Thread::sleep (1);
    CHECK (play (juce::MidiMessage::noteOn (1, 60, 1.0f), 400) == 0.0f);
    CHECK (play (juce::MidiMessage::noteOff (1, 60), 100) == 0.0f);
    shouldLetGo = true;
    other.join();
    CHECK (play ({}, -1) == 0.0f);

    instance->setNonRealtime (true);
    isHeld = shouldLetGo = false;
    std::thread exporting (hold);
    while (! isHeld) juce::Thread::sleep (1);
    std::thread letGo ([&] { juce::Thread::sleep (100); shouldLetGo = true; });
    CHECK (play (juce::MidiMessage::noteOn (1, 60, 1.0f), 0) == Approx (0.1f));
    exporting.join();
    letGo.join();
}

TEST_CASE_METHOD (Fixture, "redo brings back a plugin whose parameters changed with undo", "[plugins][clap]")
{
    run ("k = track.add('Keys'); d = device.add(k, 'Test Tone'); d.shape = square");
    REQUIRE (test::handleMessagesUntil ([&] { return read ("d1.width").starts_with ("d1.width"); }));
    REQUIRE (session.undo());
    test::handleMessagesFor (400);
    REQUIRE (session.redo());
    CHECK_THAT (read ("tracks"), ContainsSubstring ("Keys"));
    CHECK (test::handleMessagesUntil ([&] { return read ("d1.shape") == "d1.shape=Square"; }));
}

TEST_CASE_METHOD (Fixture, "a value that a CLAP plugin sets itself arrives", "[plugins][clap]")
{
    run ("k = track.add('Keys'); d = device.add(k, 'Test Tone'); d.shape = square");
    REQUIRE (test::handleMessagesUntil ([&] { return read ("d1.width").starts_with ("d1.width"); }));
    CHECK (read ("d1.Level") == "d1.Level=\"100 %\"");
    run ("d1.width = 100%");
    session.project().edit().flushState();
    CHECK (test::handleMessagesUntil ([&] { return read ("d1.Level") == "d1.Level=\"50 %\""; }));
}

TEST_CASE_METHOD (Fixture, "a plugin knows where it is in the song", "[plugins][clap]")
{
    // Its second output is the position in beats.
    run ("song.tempo = 60; tempo.set(at=2, bpm=120); k = track.add('Keys'); e = device.add(k, 'Test Echo'); device.output(e, 'Bar'); clip.add(k, at=1, len=2bar, notes='C4@1:1')");
    const auto audio = renderAudio (session.project(), { .bitDepth = 32 });
    const auto at = [&] (double seconds) { return audio.getSample (0, (int) (seconds * 44100)); };
    CHECK (at (1.0) == Approx (1.0f).margin (0.01));
    CHECK (at (3.5) == Approx (3.5f).margin (0.01));
    CHECK (at (5.0) == Approx (6.0f).margin (0.02));
}
