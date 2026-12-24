#include "EngineFixture.h"
#include "commands/PluginCommands.h"
#include "commands/Query.h"
#include "engine/ProjectFile.h"
#include "plugins/PluginLibrary.h"
#include <catch2/catch_approx.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

using namespace daw;
using Catch::Matchers::ContainsSubstring;

namespace
{
struct Fixture : test::EngineFixture
{
    commands::Session session { newProject() };

    Fixture()
    {
        auto& library = plugins::PluginLibrary::of (*engine);
        library.forgetAll();
        const auto found = library.scanNow ({ juce::FileSearchPath (DAW_TEST_PLUGIN_FOLDER), false });
        INFO (found.toString());
        REQUIRE (found.blocked.isEmpty());
        REQUIRE (library.installed().size() == 1);
    }

    std::string read (const std::string& query)
    {
        const auto text = commands::read (session, query);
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
};
}

TEST_CASE_METHOD (Fixture, "a plugin is found, added and controlled in its own words", "[plugins]")
{
    CHECK_THAT (read ("plugins('company')"), ContainsSubstring ("\"Test Plugin\" by \"Test Company\""));

    run ("k = track.add('Keys'); device.add(k, 'test plug')");
    CHECK_THAT (read ("d1"), ContainsSubstring ("Test Company"));

    run ("d1.gain = -6dB");
    CHECK (read ("d1.gain") == "d1.gain=\"-6 dB\"");
    REQUIRE (session.undo());
    CHECK (read ("d1.gain") == "d1.gain=\"0 dB\"");
    REQUIRE (session.redo());

    run ("d1.mode = warm");
    CHECK (read ("d1.Mode") == "d1.Mode=Warm");

    // The plugin's own conversion always answers 20 Hz, so these are found by searching.
    run ("d1.cutoff = 800Hz");
    CHECK_THAT (read ("d1.cutoff"), ContainsSubstring ("800"));
    run ("d1.cutoff = 5kHz");
    CHECK (read ("d1.cutoff") == "d1.cutoff=\"5.00 kHz\"");
    run ("d1.cutoff = '@0'");
    CHECK (read ("d1.cutoff") == "d1.cutoff=\"20.0 Hz\"");

    run ("d1.'Level (2)' = 0.25");
    CHECK_THAT (read ("d1.params('level')"), ContainsSubstring ("\"Level\"=0.5") && ContainsSubstring ("\"Level (2)\"=0.25"));
}

TEST_CASE_METHOD (Fixture, "a plugin is a sound like any other", "[plugins][sounds]")
{
    auto list = commands::pluginSounds (*engine);
    REQUIRE (list.size() == 1);
    CHECK (list.front().kind == "effects");
    auto& catalog = library::Catalog::get();
    catalog.setPlugins (list);
    CHECK_THAT (errorFrom ("sound.add('Test Plugin')"), ContainsSubstring ("device.add(t1, 'Test Plugin')"));

    // It only passes sound on, but what happens to an instrument is the same.
    list.front().kind = "synth";
    catalog.setPlugins (list);
    CHECK_THAT (read ("sounds('test company')"), ContainsSubstring ("\"Test Plugin\" synth: Test Company (plugin)"));
    run ("sound.add('Test Plugin')");
    CHECK_THAT (read ("d1"), ContainsSubstring ("Test Company"));
    CHECK_THAT (read ("t1"), ContainsSubstring ("\"Test Plugin\""));
    catalog.setPlugins ({});
}

TEST_CASE_METHOD (Fixture, "plugin mistakes are explained", "[plugins]")
{
    run ("k = track.add('Keys'); device.add(k, 'Test Plugin')");
    CHECK_THAT (errorFrom ("d1.gian = -6"), ContainsSubstring ("Did you mean Gain"));
    CHECK_THAT (errorFrom ("d1.cutoff = 90kHz"), ContainsSubstring ("goes from 20.0 Hz to 20.00 kHz"));
    CHECK_THAT (errorFrom ("d1.mode = purple"), ContainsSubstring ("Clean"));
    CHECK_THAT (errorFrom ("device.add(t1, 'Serum 9')"), ContainsSubstring ("there is no plugin 'Serum 9'"));
}

TEST_CASE_METHOD (Fixture, "plugin settings survive saving, deleting and a missing plugin", "[plugins]")
{
    juce::TemporaryFile file (projectfile::extension);
    run ("k = track.add('Keys'); device.add(k, 'Test Plugin')");
    run ("d1.gain = -20dB");
    run ("t1.vol = -3");
    REQUIRE (session.undo());
    REQUIRE (projectfile::save (session.project(), file.getFile()));
    CHECK (session.canRedo());

    run ("device.delete(d1)");
    REQUIRE (session.undo());
    CHECK (read ("d1.gain") == "d1.gain=\"-20 dB\"");

    {
        auto opened = projectfile::open (*engine, file.getFile());
        REQUIRE (opened);
        const commands::Session loaded (std::move (*opened));
        CHECK_THAT (*commands::read (loaded, "d1.gain"), ContainsSubstring ("-20 dB"));
    }

    // Without the plugin its settings stay in the project, for when it is back.
    engine->getPluginManager().knownPluginList.clear();
    auto opened = projectfile::open (*engine, file.getFile());
    REQUIRE (opened);
    const auto before = (*opened)->device (1)->state[te::IDs::state].toString();
    CHECK (before.isNotEmpty());
    REQUIRE (projectfile::save (**opened, file.getFile()));
    CHECK ((*opened)->device (1)->state[te::IDs::state].toString() == before);
}
