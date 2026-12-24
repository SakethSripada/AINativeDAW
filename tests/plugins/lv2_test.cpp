#include "EngineFixture.h"
#include "commands/Query.h"
#include "engine/ProjectFile.h"
#include "plugins/PluginLibrary.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

/** The plugins in test_lv2/TestLv2.cpp answer with plain numbers. */
namespace
{
struct Fixture : test::EngineFixture
{
    commands::Session session { newProject() };
    plugins::PluginLibrary& library = plugins::PluginLibrary::of (*engine);
    juce::TemporaryFile sound { ".wav" };

    Fixture()
    {
        library.forgetAll();
        const auto found = library.scanNow ({ juce::FileSearchPath (juce::File (DAW_TEST_LV2).getParentDirectory().getParentDirectory().getFullPathName()), false });
        INFO (found.toString());
        REQUIRE (library.installed().size() == 3);
        test::writeConstant (sound.getFile(), 0.5f, 88200);
    }

    void run (const std::string& script)
    {
        const auto outcome = session.run (script, {});
        if (! outcome) FAIL (outcome.error().message);
    }

    static std::string read (const commands::Session& s, const std::string& query)
    {
        const auto text = commands::read (s, query);
        return text ? text->substr (text->find ('\n') + 1) : "error: " + text.error().message;
    }

    float valueAt (const Project& project, double seconds)
    {
        return renderAudio (project, { .bitDepth = 32 }).getSample (0, (int) (seconds * 44100));
    }

    void addEffect (const std::string& name)  { run ("a = track.add('Audio'); audio.add(a, '" + sound.getFile().getFullPathName().toStdString() + "', at=1); device.add(a, '" + name + "')"); }
};
}

TEST_CASE_METHOD (Fixture, "LV2 plugins are told apart by what they are", "[plugins][lv2]")
{
    const auto list = library.installed();
    CHECK (list[0].name == "Test Gain");
    CHECK_FALSE (list[0].isInstrument);
    CHECK (list[2].name == "Test Voice");
    CHECK (list[2].isInstrument);
    CHECK (list[0].manufacturerName == juce::String::fromUTF8 ("M\xc3\xa4ker"));

    run ("k = track.add('Keys'); device.add(k, 'Test Voice'); clip.add(k, at=1, len=1bar, notes='C4@1:1')");
    CHECK (valueAt (session.project(), 0.25) == Approx (0.25f).margin (0.001));
    CHECK (valueAt (session.project(), 0.75) == Approx (0.0f).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "an LV2 plugin whose channels can't be connected isn't loaded, and says why", "[plugins][lv2]")
{
    addEffect ("Test Muddle");
    CHECK (read (session, "d1").find ("describes its channels wrongly") != std::string::npos);
    CHECK (valueAt (session.project(), 0.5) == Approx (0.5f).margin (0.001));      // the sound passes it
}

TEST_CASE_METHOD (Fixture, "the delay of an LV2 plugin is made up for from the first sample", "[plugins][lv2]")
{
    addEffect ("Test Gain");
    const auto audio = renderAudio (session.project(), { .bitDepth = 32 });
    int first = 0;
    while (first < audio.getNumSamples() && std::abs (audio.getSample (0, first)) < 0.1f) ++first;
    CHECK (first < 8);
}

TEST_CASE_METHOD (Fixture, "values of an LV2 plugin that never played are saved, also those without a port", "[plugins][lv2]")
{
    addEffect ("Test Gain");
    run ("d1.Gain = '@0.25'; d1.Depth = '@0.5'; d1.Count = 64");
    CHECK (read (session, "d1.Count") == "d1.Count=64");
    juce::TemporaryFile file (projectfile::extension);
    REQUIRE (projectfile::save (session.project(), file.getFile()));

    auto opened = projectfile::open (*engine, file.getFile());
    REQUIRE (opened);
    const commands::Session again (std::move (*opened));
    CHECK (read (again, "d1.Gain") == read (session, "d1.Gain"));
    CHECK (read (again, "d1.Count") == "d1.Count=64");
    CHECK (read (again, "d1.Bypass") == "d1.Bypass=Off");
    CHECK (read (again, "d1.Depth") == read (session, "d1.Depth"));
    CHECK (valueAt (session.project(), 0.5) == Approx (0.125f).margin (0.001));
    CHECK (valueAt (again.project(), 0.5) == Approx (0.125f).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "presets of LV2 plugins have the values without a port too", "[plugins][lv2][presets]")
{
    addEffect ("Test Gain");
    run ("d1.Gain = '@0.25'; d1.Depth = '@0.5'");
    run ("plugin.savePreset(d1, 'Half')");
    run ("d1.Gain = '@1'; d1.Depth = '@1'");
    run ("plugin.preset(d1, 'half')");
    CHECK (read (session, "d1.Gain") == "d1.Gain=0.5");
    CHECK (read (session, "d1.Depth") == "d1.Depth=0.5");
    REQUIRE (session.undo());
    CHECK (read (session, "d1.Depth") == "d1.Depth=1");
}
