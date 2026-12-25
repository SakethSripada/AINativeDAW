#include "EngineFixture.h"
#include "commands/PresetSound.h"
#include "commands/Query.h"
#include "devices/Catalog.h"
#include "dsp/devices/drum/DrumParameters.h"
#include "library/PresetFacts.h"
#include "library/Presets.h"

using namespace daw;
using namespace daw::commands;

namespace
{
struct PresetFixture : test::EngineFixture
{
    Session session { newProject() };

    std::string run (const std::string& script, bool isAgent = false)
    {
        Session::ScriptOptions options;
        if (isAgent) options.mayUseFile = [] (const juce::File&) { return false; };
        const auto outcome = session.run (script, options);
        return outcome ? "" : outcome.error().message;
    }

    std::string get (const std::string& query)
    {
        const auto text = read (session, query);
        REQUIRE (text);
        return text->substr (text->find ('\n') + 1);
    }
};

bool contains (const std::string& text, const std::string& part)    { return text.find (part) != std::string::npos; }
}

TEST_CASE_METHOD (PresetFixture, "every factory preset loads", "[presets]")
{
    // How they sound is up to the gates. This is about the way into a project.
    REQUIRE (run ("t = track.add('T')") == "");
    std::set<std::string> names;
    std::map<std::string, int> perModel;

    for (auto& p : presets::all())
    {
        if (! p.isFactory) continue;                    // saved by another test
        INFO (p.device << " " << p.name);
        CHECK (names.insert (juce::String (p.name).toLowerCase().toStdString()).second);      // lists of all devices show them too
        for (auto& [setting, value] : p.settings) if (p.device == "drum" && setting == "model") ++perModel[value];

        if (! presets::missingSound (p).empty()) continue;     // its sound pack isn't on this machine
        REQUIRE (run ("device.add(t1, '" + p.device + "', preset='" + p.name + "')") == "");
        CHECK (session.project().devicesOn ({ Kind::track, 1 }).size() == p.following.size() + 1);
        REQUIRE (session.undo());
        REQUIRE (session.project().devicesOn ({ Kind::track, 1 }).empty());
    }

    CHECK (names.size() >= 200);
    for (auto model : dsp::drum::models)
    {
        INFO (model);
        CHECK (perModel.contains (std::string (model)));
    }
}

TEST_CASE_METHOD (PresetFixture, "a long list of presets comes in pages", "[presets]")
{
    const auto first = get ("presets('drum')"), second = get ("presets('drum', page=2)");
    CHECK (std::count (first.begin(), first.end(), '\n') == 30);
    CHECK (contains (first, ", page 1 of "));
    CHECK (contains (first, "presets('drum', page=2) has more"));
    CHECK (contains (second, ", page 2 of "));
    CHECK (first.substr (0, first.find ('\n')) != second.substr (0, second.find ('\n')));

    // A page that doesn't exist gives the last one.
    const auto total = std::to_string (std::stoi (first.substr (first.find (", page 1 of ") + 12)));
    CHECK (contains (get ("presets('drum', page=99)"), "page " + total + " of " + total));
}

TEST_CASE_METHOD (PresetFixture, "a preset replaces the settings in one step", "[presets]")
{
    REQUIRE (run ("t = track.add('T'); d = device.add(t, 'drum'); d.pan = 50%; d.active = off") == "");
    REQUIRE (run ("preset.load(d1, 'tight snare')") == "");
    CHECK (get ("d1.model") == "d1.model=Snare");
    CHECK (get ("d1.pan") == "d1.pan=0%");              // not in the preset
    CHECK (get ("d1.active") == "d1.active=off");       // not a sound setting
    REQUIRE (session.undo());
    CHECK (get ("d1.pan") == "d1.pan=50%");
    CHECK (get ("d1.model") == "d1.model=Kick");

    CHECK (contains (run ("preset.load(d1, 'hat')"), "could be"));
    CHECK (contains (run ("preset.load(d1, 'Clean 808')"), "drum has no preset"));
    CHECK (contains (run ("device.add(t1, 'utility', preset='Tight Snare')"), "utility has no preset"));
}

TEST_CASE_METHOD (PresetFixture, "a saved preset is a text file that brings the sound back", "[presets]")
{
    REQUIRE (run ("t = track.add('T'); d = device.add(t, 'drum', preset='Tight Snare'); d.drive = 12dB; preset.save(d, 'My crack', tags='snare\\n loud')") == "");
    const auto saved = presets::readFolder (presets::userFolder());
    const auto mine = std::find_if (saved.begin(), saved.end(), [] (auto& p) { return p.name == "My crack"; });
    REQUIRE (mine != saved.end());
    CHECK (contains (mine->toString(), "drive = 12dB"));
    CHECK (contains (mine->toString(), "model = Snare"));
    CHECK (! contains (mine->toString(), "velocity"));

    REQUIRE (run ("e = device.add(t1, 'utility'); device.delete(d1); device.add(t1, 'drum', preset='My crack')") == "");
    CHECK (get ("d3.drive") == "d3.drive=12dB");
    CHECK (contains (get ("presets('crack loud')"), "\"My crack\" drum (user's): \"snare"));

    // The user may save over it, an agent may not, and nobody over a factory preset.
    CHECK (run ("d3.drive = 3dB; preset.save(d3, 'My crack')") == "");
    CHECK (contains (run ("preset.save(d3, 'my crack')", true), "already has a preset"));
    CHECK (contains (run ("preset.save(d3, 'Tight Snare')"), "comes with the application"));
    CHECK (contains (run ("preset.save(d3, '../../escape')", true), "can't be the name of a file"));
    CHECK (run ("preset.save(d3, 'From an agent')", true) == "");
}

TEST_CASE_METHOD (PresetFixture, "a preset is only saved when the whole step succeeds", "[presets]")
{
    REQUIRE (run ("t = track.add('T'); device.add(t, 'drum')") == "");
    CHECK (! run ("preset.save(d1, 'Too early'); track.delete(t9)").empty());

    Session::ScriptOptions check;
    check.mode = Session::Mode::check;
    REQUIRE (session.run ("preset.save(d1, 'Too early')", check));
    CHECK (contains (get ("presets('Too early')"), "no preset"));
}

TEST_CASE_METHOD (PresetFixture, "presets can be found without knowing their names", "[presets]")
{
    CHECK (contains (get ("presets('trap snare')"), "\"Tight Snare\" drum"));
    CHECK (! contains (get ("presets('trap snare')"), "Clap"));
    CHECK (get ("presets('hihat')") == get ("presets('hat')"));
    CHECK (contains (get ("presets('hihat')"), "\"Crisp Hat\" drum"));
    CHECK (contains (get ("presets('teapot')"), "no preset"));

    // The name itself comes first, whatever else has the word in its tags.
    CHECK (get ("presets('Tight Snare')").starts_with ("\"Tight Snare\" drum"));
    CHECK (get ("presets('category=bell genre=trap')").find ("drum") == std::string::npos);
    CHECK (contains (get ("presets('device=reverb')"), "reverb"));
    CHECK (contains (help ("drum"), "Bongo Tap, "));
    CHECK (contains (help ("cowbell"), "\"Phonk Cowbell\" drum"));
}

TEST_CASE ("files that aren't presets are left out", "[presets]")
{
    CHECK (! presets::parse ("x", "drive = 3dB"));
    CHECK (! presets::parse ("x", "device = teapot"));
    CHECK (! presets::parse ("x", "device = drum\nnonsense"));
    CHECK (presets::parse ("x", "# mine\ndevice=drum\r\ndrive=3dB\r\n"));
}
