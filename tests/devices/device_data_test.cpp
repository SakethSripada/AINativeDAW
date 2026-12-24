#include "commands/SessionFixture.h"
#include "commands/DeviceSettings.h"
#include "commands/ProjectFiles.h"
#include "devices/Catalog.h"
#include "dsp/StepLevels.h"
#include "engine/ProjectFile.h"
#include "library/Presets.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;
using dsp::test::StepLevels;

namespace
{
struct Fixture : test::SessionFixture
{
    juce::File folder = juce::File::createTempFile ("texts");

    Fixture()
    {
        if (devices::findType (StepLevels::typeId) == nullptr)
            devices::addType ({ StepLevels::typeId, "Step Levels", "Test", [] () -> std::unique_ptr<dsp::Processor> { return std::make_unique<StepLevels>(); } });

        folder.createDirectory();
        run ("t = track.add('T'); device.add(t, 'steplevels'); clip.add(t, at=1, len=1bar, notes='1:4')");
    }

    ~Fixture()      { folder.deleteRecursively(); }

    juce::File fileWith (const char* name, const char* text)
    {
        const auto file = folder.getChildFile (name);
        file.getParentDirectory().createDirectory();
        file.replaceWithText (text);
        return file;
    }

    static std::string pathOf (const juce::File& f)     { return f.getFullPathName().toStdString(); }

    /** The peak of each beat; one takes half a second. */
    std::vector<float> beats (const Project& project)
    {
        const auto audio = renderAudio (project);
        std::vector<float> peaks;
        for (int b = 0; b < 4; ++b) peaks.push_back (audio.getMagnitude (0, b * 22050 + 2000, 18000));
        return peaks;
    }

    void checkBeats (const Project& project, std::vector<float> expected)
    {
        const auto heard = beats (project);
        for (std::size_t i = 0; i < expected.size(); ++i) { INFO ("beat " << i + 1); CHECK (heard[i] == Approx (expected[i]).margin (0.002)); }
    }
};
}

TEST_CASE_METHOD (Fixture, "a device's text is set, heard, undone and copied", "[devices][data]")
{
    checkBeats (session.project(), { 1, 1, 1, 1 });
    run ("d1.height = 80%; d1.height = 100%");         // from now on the parameter is in the saved state
    const auto before = state();

    const auto outcome = run ("device.set(d1, 'steps=\"1 .5 .25 0\"; height=50%')");
    REQUIRE (outcome.changes.size() == 2);
    CHECK (outcome.changes[0].toString() == "d1.steps \"\" > \"1 .5 .25 0\"");
    checkBeats (session.project(), { .5f, .25f, .125f, 0 });
    CHECK (get ("d1") == "d1 steplevels on=t1 steps=\"1 .5 .25 0\" height=50% (1 more at default)");
    CHECK (get ("d1.steps") == "d1.steps=\"1 .5 .25 0\"");

    REQUIRE (session.undo());
    CHECK (state() == before);
    checkBeats (session.project(), { 1, 1, 1, 1 });
    REQUIRE (session.redo());
    checkBeats (session.project(), { .5f, .25f, .125f, 0 });

    // A copy has a text of its own.
    run ("device.copy(d1); device.delete(d1)");
    run ("d2.steps = '.25'; d2.height = 100%");
    checkBeats (session.project(), { .25f, .25f, .25f, .25f });
    REQUIRE (session.undo());
    REQUIRE (session.undo());
    checkBeats (session.project(), { .5f, .25f, .125f, 0 });

    run ("d1.steps = ''");
    CHECK (get ("d1.steps") == "d1.steps=\"\"");
    checkBeats (session.project(), { .5f, .5f, .5f, .5f });
}

TEST_CASE_METHOD (Fixture, "a wrong text is refused with the reason and changes nothing", "[devices][data]")
{
    run ("d1.steps = '1 0'; d1.height = 80%; d1.height = 100%");
    CHECK (errorFrom ("d1.steps = '1 loud'") == "line 1: d1.steps: 'loud' is not a level from 0 to 1");
    CHECK (contains (errorFrom ("device.set(d1, 'height=50%; steps=1 7; heigt=3; scale=/no/such/file')"),
                     "steps: '7' is not a level from 0 to 1\nd1 has no 'heigt'. Did you mean height?\nscale: there is no file /no/such/file"));
    CHECK (contains (errorFrom ("device.set(d1, 'steps=1; height=500%')"), "height: 500% is outside"));
    CHECK (contains (errorFrom ("d1.steps = '1\n0'"), "one line"));
    CHECK (contains (errorFrom ("d1.steps = '" + juce::String::repeatedString ("1 ", 11000).toStdString() + "'"), "longer than"));
    checkBeats (session.project(), { 1, 0, 1, 0 });

    commands::Session::ScriptOptions agent;
    agent.mayUseFile = [] (const juce::File&) { return false; };
    CHECK (contains (errorFrom ("d1.scale = '" + pathOf (fileWith ("scale.txt", "0.5")) + "'", agent), "agents may not use files there"));
}

TEST_CASE_METHOD (Fixture, "device.set reads names, quotes and plain values", "[devices][data]")
{
    const auto list = [] (std::string_view text)
    {
        const auto settings = commands::parseSettings (text);
        if (! settings) return "! " + settings.error().message;
        std::string result;
        for (auto& [name, value] : *settings) result += name + "[" + value + "]";
        return result;
    };

    CHECK (list ("a=1; b.c = Low Pass ;\n d='x; y=\\'z\\''; Filter 1 Freq=2kHz;") == "a[1]b.c[Low Pass]d[x; y='z']Filter 1 Freq[2kHz]");
    CHECK (list ("a=''; b=\"C:\\dir\"") == "a[]b[C:\\dir]");
    CHECK (list ("") == "! there is nothing to set; write name=value; name=value");
    CHECK (list ("a") == "! 'a' has no value; write name=value; name=value");
    CHECK (list ("a=;b=1").starts_with ("! a has no value"));
    CHECK (list ("a='1").starts_with ("! the quote after a"));
    CHECK (list ("a='1' b=2").starts_with ("! a semicolon is missing after a"));
    CHECK (list ("=1").starts_with ("! a value has no name"));
}

TEST_CASE_METHOD (Fixture, "help and lists tell about texts in few words", "[devices][data]")
{
    const auto text = commands::help ("steplevels");
    CHECK (contains (text, "\n  steps: Steps, pattern. A level from 0 to 1 for each beat, starting again at the end. Example: 1 .5 .25"));
    CHECK (contains (text, "\n  scale: Scale, path of a file."));
    CHECK (contains (commands::help ("device.set"), "name=value"));

    run ("d1.steps = '" + juce::String::repeatedString ("0.25 ", 200).toStdString() + "'");
    CHECK (get ("d1").size() < 160);
    CHECK (get ("d1.steps").size() > 900);
    CHECK (session.stepsSince (0).back().changes[0].after.size() < 70);
}

TEST_CASE_METHOD (Fixture, "texts and their files are saved, moved and collected with the project", "[devices][data]")
{
    const auto elsewhere = fileWith ("elsewhere/scale.txt", "0.5"), song = folder.getChildFile ("song/Beat.song");
    run ("device.set(d1, 'steps=\"1 0.5\"; scale=\"" + juce::String (pathOf (elsewhere)).replace ("\\", "\\\\").toStdString() + "\"')");
    checkBeats (session.project(), { .5f, .25f, .5f, .25f });

    const auto uses = commands::filesUsed (session.project());
    REQUIRE (uses.size() == 1);
    CHECK (uses[0].property == "scale");
    CHECK (uses[0].file == elsewhere);

    const auto inside = fileWith ("song/Samples/scale.txt", "0.5");
    run (commands::scriptToReplace (session.project(), { { elsewhere, inside } }));
    REQUIRE (projectfile::save (session.project(), song));
    CHECK (song.loadFileAsString().contains ("scale=\"Samples/scale.txt\""));
    elsewhere.getParentDirectory().deleteRecursively();

    const auto moved = folder.getChildFile ("moved");
    REQUIRE (song.getParentDirectory().moveFileTo (moved));
    {
        const auto opened = projectfile::open (*engine, moved.getChildFile ("Beat.song"));
        REQUIRE (opened);
        CHECK (projectfile::missingFiles (**opened).empty());
        checkBeats (**opened, { .5f, .25f, .5f, .25f });
    }

    // Without the file the device plays as it does without one, and says so.
    moved.getChildFile ("Samples/scale.txt").deleteFile();
    auto opened = projectfile::open (*engine, moved.getChildFile ("Beat.song"));
    REQUIRE (opened);
    CHECK (projectfile::missingFiles (**opened).size() == 1);
    checkBeats (**opened, { 1, .5f, 1, .5f });
    const commands::Session loaded (std::move (*opened));
    CHECK (contains (*commands::read (loaded, "d1"), "(not in use: the file can't be read)"));
}

TEST_CASE_METHOD (Fixture, "a preset holds the texts of a device", "[devices][data]")
{
    presets::setUserFolder (folder.getChildFile ("presets"));
    run ("d1.steps = '1 0.25'; preset.save(d1, 'Halves', tags='test')");
    run ("d1.steps = '0.5'; e = device.add(t1, 'steplevels'); device.delete(e); preset.load(d1, 'Halves')");
    CHECK (get ("d1.steps") == "d1.steps=\"1 0.25\"");
    presets::setUserFolder ({});
}

TEST_CASE_METHOD (Fixture, "projects from before texts existed open as they were", "[devices][data]")
{
    auto old = session.project().edit().state.createCopy();
    CHECK (! old.toXmlString().contains (ids::deviceTexts.toString()));
    CHECK (! old.toXmlString().contains (ids::deviceFiles.toString()));
    checkBeats (*openProject (*engine, old), { 1, 1, 1, 1 });
}
