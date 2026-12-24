#include "commands/SessionFixture.h"
#include "base/OldNames.h"
#include "commands/Registry.h"
#include "engine/ProjectFile.h"
#include "library/PresetWords.h"
#include "library/Presets.h"
#include "modulation/Parameters.h"
#include "sampled/Packs.h"
#include "sampled/TestSounds.h"
#include <catch2/generators/catch_generators.hpp>

/** Projects, scripts, presets and packs from before the names became American. The files in data were
    written by the program as it was then, and the levels are what it played. */
using namespace daw;

namespace
{
const juce::File dataFolder { DAW_NAMES_DATA };

/** How loud each twentieth of a second is, and how loud its highs are, in decibels. */
std::vector<float> levelsOf (const juce::AudioBuffer<float>& audio)
{
    constexpr int step = 2205;
    std::vector<float> levels;

    for (int start = 0; start + step <= audio.getNumSamples(); start += step)
    {
        double all = 0, highs = 0;
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
            for (int i = start + 1; i < start + step; ++i)
            {
                const double x = audio.getSample (channel, i), change = x - audio.getSample (channel, i - 1);
                all += x * x;
                highs += change * change;
            }

        for (double power : { all, highs }) levels.push_back ((float) (10.0 * std::log10 (std::max (1.0e-6, power / step / audio.getNumChannels()))));
    }

    return levels;
}

/** Where two songs differ the most, in decibels. */
float differenceBetween (const std::vector<float>& a, const std::vector<float>& b)
{
    REQUIRE (a.size() == b.size());
    float most = 0;
    for (std::size_t i = 0; i < a.size(); ++i) most = std::max (most, std::abs (a[i] - b[i]));
    return most;
}

struct OldFiles : test::SessionFixture
{
    sampled::test::Folder folder { "old-names" };
    const juce::File work { juce::String (folder.path.string()) };

    OldFiles()
    {
        REQUIRE (dataFolder.getChildFile ("old").copyDirectoryTo (work.getChildFile ("packs/old")));
        sampled::setPackFolder (folder.path / "packs");
        folder.write ("Quiet.wav", sampled::test::wav (sampled::test::tone (330, 0.3, 0.05f)));

        const auto preset = presets::parse ("Old Sweep", dataFolder.getChildFile ("Old Sweep.preset").loadFileAsString());
        if (! preset) FAIL (preset.error().message);
        REQUIRE (presets::save (*preset, true));
    }

    ~OldFiles()                                         { sampled::setPackFolder ({}); }

    std::string script (const juce::String& name) const
    {
        return dataFolder.getChildFile (name + ".txt").loadFileAsString().replace ("@FOLDER@", work.getFullPathName()).toStdString();
    }

    std::vector<float> play (const Project& project)    { return levelsOf (renderAudio (project)); }

    static std::vector<float> oldLevels (const juce::String& name)
    {
        std::vector<float> levels;
        for (auto& number : juce::StringArray::fromTokens (dataFolder.getChildFile (name + ".levels").loadFileAsString().trim(), false)) levels.push_back (number.getFloatValue());
        return levels;
    }
};
}

/** A song that has them all somewhere, with one of the old names in it. */
struct Song { const char* name; const char* oldName; };
#define OLD_SONGS GENERATE (Song { "phaser", "centre" }, Song { "gate", "quantise" }, Song { "sampler", "normalise" }, Song { "recorded", "humanise" }, \
                            Song { "notes", "humanise" }, Song { "preset", "centre" }, Song { "voice", "centre" })

constexpr float inaudible = 0.3f;                       // decibels: room for other compilers and processors

TEST_CASE_METHOD (OldFiles, "projects saved with the old names open, play and are saved as before", "[names]")
{
    const auto [name, oldName] = OLD_SONGS;
    INFO (name);
    const auto text = dataFolder.getChildFile (juce::String (name) + ".song").loadFileAsString();
    const auto file = work.getChildFile ("Old.song"), again = work.getChildFile ("Again.song");

    const auto open = [&] (const juce::String& content)
    {
        REQUIRE (file.replaceWithText (content));
        auto project = projectfile::open (*engine, file);
        if (! project) FAIL (project.error().message);
        return std::move (*project);
    };

    const auto project = open (text);
    CHECK (differenceBetween (play (*project), oldLevels (name)) < inaudible);

    REQUIRE (projectfile::save (*project, again));
    const auto saved = again.loadFileAsString();
    for (auto* place : { "centre=\"", "normalise=\"", "quantise=\"", "humanise=\"", "paramID=\"centre\"", "paramID=\"normalise\"", "paramID=\"quantise\"", "paramID=\"humanise\"", "\"humanise\"" })
        CHECK (saved.contains (place) == text.contains (place));

    // The check above would mean little if the song sounded the same without these settings.
    CHECK (differenceBetween (play (*open (text.replace (oldName, "forgotten"))), oldLevels (name)) > 1.0f);
}

TEST_CASE_METHOD (OldFiles, "scripts and presets with the old names do what they did", "[names]")
{
    const auto [name, oldName] = OLD_SONGS;
    INFO (name);
    run (script (name));
    CHECK (differenceBetween (play (session.project()), oldLevels (name)) < inaudible);
}

TEST_CASE_METHOD (OldFiles, "scripts with the new names do the same", "[names]")
{
    const auto [name, oldName] = OLD_SONGS;
    INFO (name);
    const auto now = currentName (script (name));
    REQUIRE ((now != script (name) || juce::String (name) == "preset"));
    run (now);
    CHECK (differenceBetween (play (session.project()), oldLevels (name)) < inaudible);
}

TEST_CASE_METHOD (OldFiles, "replies use the new names, whatever was asked", "[names]")
{
    run (script ("phaser"));
    CHECK (contains (get ("d2.centre"), "d2.center=3000Hz"));
    CHECK (contains (get ("d4.centre.automation"), "2=100Hz"));
    CHECK (contains (get ("t1.colour"), "t1.color="));
    CHECK (contains (get ("d2"), "center=3000Hz"));
    CHECK (contains (get ("tracks(colour=#62b0c4)"), "t1"));
    CHECK (contains (commands::help ("notes.quantise"), "notes.quantize("));
    CHECK (contains (commands::help ("humanise"), "humanize: "));
    CHECK (contains (commands::help ("colour"), "track.color"));
    CHECK (contains (get ("presets('humanise')"), "humanize"));
    CHECK (contains (get ("presets('equaliser')"), " eq"));

    run ("device.set(d2, 'centre=1kHz'); d2.centre += 500");
    CHECK (contains (get ("d2"), "center=1500Hz"));
    REQUIRE (session.undo());
    CHECK (contains (get ("d2"), "center=3000Hz"));
    CHECK (contains (errorFrom ("d2.centr = 1kHz"), "center"));
}

TEST_CASE_METHOD (OldFiles, "a preset is written with the new names, in the place of the old file", "[names]")
{
    const auto preset = presets::find ("Old Sweep", std::string (devices::findType ("humanise")->id));
    REQUIRE (preset);
    const auto text = preset->toString();
    CHECK (currentName (text) == text);
    CHECK (contains (text, "[humanize]"));
    CHECK (contains (text, "modulation.center 300Hz..4kHz"));
    CHECK (contains (text, "route = modulation.center 30%"));
    CHECK (presets::userFolder().getChildFile ("humanise/Old Sweep.preset").loadFileAsString().toStdString() == text);
}

TEST_CASE_METHOD (OldFiles, "sound packs name their license in either spelling", "[names]")
{
    CHECK (contains (sampled::creditsText(), "Sine by Nobody, CC0-1.0"));

    const auto list = work.getChildFile ("packs/old/pack.json");
    const auto renamed = list.loadFileAsString().replace ("\"licence\"", "\"license\"").replace ("\"licenceFile\"", "\"licenseFile\"");
    REQUIRE (list.replaceWithText (renamed));
    CHECK (contains (sampled::creditsText(), "Sine by Nobody, CC0-1.0"));

    REQUIRE (list.replaceWithText (renamed.replace ("LICENCES/sine.txt", "LICENCES/gone.txt")));
    CHECK (sampled::installedPacks().empty());
}

/** tools/spelling looks at everything that is written in the code. This looks at what comes out. */
TEST_CASE ("nothing that people or agents can use is listed under an old name", "[names]")
{
    const auto check = [] (std::string_view text) { CHECK (currentName (text) == text); };

    for (auto& c : commands::Registry::get().commands()) for (auto& text : { c.signature(), c.doc, c.example }) check (text);
    for (auto& p : commands::Registry::get().properties()) for (auto& text : { p.name, p.doc }) check (text);

    for (auto& type : devices::catalog())
    {
        for (auto text : { type.id, type.name, type.description, type.category, type.searchWords }) check (text);
        check (commands::help (std::string (type.id)));

        for (auto& p : type.create()->parameters())
        {
            for (auto text : { p.id, p.name, p.description }) check (text);
            for (auto choice : p.choices) check (choice);
        }
    }

    for (auto& type : modulation::types())
    {
        for (auto text : { type.id, type.name, type.description }) check (text);
        check (commands::help (std::string (type.id)));
        for (auto& p : type.parameters)
        {
            for (auto text : { p.id, p.name, p.description }) check (text);
            for (auto choice : p.choices) check (choice);
        }
    }

    for (auto& category : presets::categories())
    {
        for (auto text : { category.name, category.title }) check (text);
        for (auto kind : category.kinds) check (kind);
    }
    for (auto list : { presets::characters(), presets::genres() }) for (auto word : list) check (presets::shownWord (word));

    for (auto& preset : presets::all())
        if (preset.isFactory) for (auto& text : { preset.name, preset.toString() }) check (text);
}
