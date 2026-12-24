#include "commands/SessionFixture.h"
#include "commands/PresetCommands.h"
#include "engine/Export.h"
#include "engine/ProjectFile.h"
#include "sampled/Packs.h"
#include "sampled/TestSounds.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::test;
namespace tones = daw::sampled::test;

namespace
{
/** A session with one sound pack, whatever is installed on this machine. */
struct Sounds : SessionFixture
{
    tones::Folder folder { "sound-commands" };

    Sounds()
    {
        tones::writeTonePack (folder);
        sampled::setPackFolder (folder.path);
    }

    ~Sounds()                                           { sampled::setPackFolder ({}); }

    std::string noticesOf (const std::string& script, commands::Session::ScriptOptions options = {})
    {
        std::string all;
        for (auto& n : run (script, options).notices) all += n + "\n";
        return all;
    }

    std::string noteFile (const char* name, double hz)  { return folder.write (std::string ("loose/") + name, tones::wav (tones::tone (hz, 0.5))).string(); }
};
}

TEST_CASE_METHOD (Sounds, "a script finds recorded sounds and gives one to an instrument", "[commands][sounds]")
{
    CHECK (contains (noticesOf ("sound.list('sine')"), "tones/Tones"));
    CHECK_FALSE (contains (noticesOf ("sound.list('harp')"), "tones/Tones"));

    run ("t = track.add('Keys'); d = device.add(t, 'instrument'); d.sound = 'tones/Tones'; d.releaseScale = 2");
    CHECK (contains (get ("d1"), "tones/Tones"));

    CHECK (contains (errorFrom ("d1.sound = 'tones/Harp'"), "has no Harp"));
    CHECK (contains (errorFrom ("d1.sound = 'strings/Harp'"), "Harp isn't installed"));
}

TEST_CASE_METHOD (Sounds, "samples become a sound pack that an instrument plays", "[commands][sounds]")
{
    const auto a = noteFile ("Bar A3.wav", 220), b = noteFile ("Bar A4.wav", 440);
    run ("sound.import(['" + a + "', '" + b + "'], name='Glass Bar')");
    CHECK (contains (noticesOf ("sound.list('glass')"), "Glass Bar"));

    const auto sound = sampled::findSound ("Glass Bar");
    REQUIRE (sound);
    run ("t = track.add('Bars'); d = device.add(t, 'instrument'); d.sound = '" + sound->id + "'");
}

TEST_CASE_METHOD (Sounds, "an import says what it can't use", "[commands][sounds]")
{
    const auto a = noteFile ("Bar A3.wav", 220);
    const auto font = folder.write ("loose/broken.sf2", "RIFF of something else").string(), sfz = folder.write ("loose/some.sfz", "<region>").string();
    CHECK (contains (errorFrom ("sound.import(['/nowhere/A3.wav'])"), "/nowhere/A3.wav"));
    CHECK (contains (errorFrom ("sound.import(['" + font + "'])"), "SoundFont"));
    CHECK (contains (errorFrom ("sound.import(['" + sfz + "'])"), "SFZ"));
    CHECK (contains (errorFrom ("sound.import(['" + font + "', '" + a + "'])"), "by itself"));
    CHECK (sampled::installedPacks().size() == 1);
}

TEST_CASE_METHOD (Sounds, "an agent can add a sound pack but not replace one", "[commands][sounds]")
{
    const auto a = noteFile ("Bar A3.wav", 220);
    commands::Session::ScriptOptions agent;
    agent.mayUseFile = [] (const juce::File&) { return true; };
    run ("sound.import(['" + a + "'], name='New Bar')", agent);
    CHECK (sampled::installedPacks().size() == 2);
    errorFrom ("sound.import(['" + a + "'], name='New Bar')", agent);
    run ("sound.import(['" + a + "'], name='New Bar')");
}

TEST_CASE_METHOD (Sounds, "a sound is kept with its pack, so that another of the same name changes nothing", "[commands][sounds]")
{
    run ("t = track.add('Keys'); d = device.add(t, 'instrument'); d.sound = 'Tones'");
    CHECK (contains (get ("d1.sound"), "tones/Tones"));

    std::filesystem::copy (folder.path / "tones", folder.path / "other", std::filesystem::copy_options::recursive);
    CHECK (contains (errorFrom ("d1.sound = 'Tones'"), "several sounds"));
    CHECK (projectfile::missingSounds (session.project()).empty());
}

TEST_CASE_METHOD (Sounds, "a new instrument says that it needs a sound, and what its sound can do", "[commands][sounds]")
{
    CHECK (contains (noticesOf ("t = track.add('Keys'); d = device.add(t, 'instrument')"), "d1 is silent until its sound is set"));
    CHECK (contains (get ("d1"), "no sound, so it is silent"));

    CHECK (noticesOf ("d1.sound = 'tones/Tones'; d1.c1 = 50").empty());
    CHECK (contains (get ("d1"), "plays C-1 to G9"));
    CHECK (contains (get ("d1"), "controls c1 \"Second tone\""));
    CHECK (contains (noticesOf ("d1.c4 = 50"), "d1.c4 does nothing, because this sound has only 1"));
}

TEST_CASE_METHOD (Sounds, "a drum kit tells which key is which drum", "[commands][sounds]")
{
    std::string kit, scale;
    for (int key : { 36, 38, 42, 46, 49 }) kit += "<region> sample=samples/A4.wav key=" + std::to_string (key) + "\n";
    folder.write ("tones/Kit.sfz", kit);
    folder.write ("tones/Timpani.sfz", "<region> sample=samples/A4.wav lokey=36 hikey=49\n");
    folder.write ("tones/pack.json", R"({ "name": "Tones", "sounds": [ { "name": "Kit", "file": "Kit.sfz", "category": "drums" }, { "name": "Timpani", "file": "Timpani.sfz", "category": "drums" } ] })");

    CHECK (contains (noticesOf ("sound.list('kit')"), "plays C2 to C#3: kick C2, snare D2, closed hat F#2, open hat A#2, crash C#3"));
    CHECK (contains (noticesOf ("sound.list('timpani')"), "plays C2 to C#3\n"));
    run ("t = track.add('Drums'); d = device.add(t, 'instrument'); d.sound = 'tones/Kit'");
    CHECK (contains (get ("d1"), "kick C2, snare D2"));
}

TEST_CASE_METHOD (Sounds, "presets whose sounds aren't there come last and say so", "[commands][sounds]")
{
    const auto list = commands::listPresets ("piano") + "\n" + commands::listPresets ("piano page=2");
    const auto recorded = list.find ("\"Concert Piano\" instrument");
    REQUIRE (recorded != std::string::npos);
    CHECK (contains (list.substr (recorded, list.find ('\n', recorded) - recorded), "its sound pack isn't installed"));
    CHECK_FALSE (contains (list.substr (0, list.find ('\n')), "isn't installed"));

    run ("t = track.add('Keys')");
    const auto error = errorFrom ("device.add(t1, 'instrument', preset='Concert Piano')");
    CHECK (contains (error, "Concert Grand isn't installed. It belongs to the sound pack 'core-piano'"));
    CHECK_FALSE (contains (error, "wrong"));

    // Without a folder there is no path to name.
    sampled::setPackFolder ({});
    if (sampled::packFolder().empty()) CHECK (contains (errorFrom ("device.add(t1, 'instrument', preset='Concert Piano')"), "'core-piano'"));
    if (sampled::packFolder().empty()) CHECK (noticesOf ("sound.list()") == "no sound packs are installed\n");
}

TEST_CASE_METHOD (Sounds, "an import that is only checked doesn't claim to be done", "[commands][sounds]")
{
    const auto a = noteFile ("Bar A3.wav", 220);
    const auto notice = noticesOf ("sound.import(['" + a + "'], name='Later')");
    CHECK_FALSE (contains (notice, "imported"));
    CHECK (contains (notice, "from the next one on"));
    CHECK (contains (commands::help ("sound.import"), "the next one can use it"));
}

TEST_CASE_METHOD (Sounds, "a recorded sound that has gone is missed", "[commands][sounds]")
{
    run ("t = track.add('Keys'); d = device.add(t, 'instrument'); d.sound = 'tones/Tones'; clip.add(t, at=1, len=1bar, notes='A4@1:4')");
    CHECK (projectfile::missingSounds (session.project()).empty());
    std::filesystem::remove_all (folder.path / "tones");
    const auto missing = projectfile::missingSounds (session.project());
    REQUIRE (missing.size() == 1);
    CHECK (contains (missing[0], "Tones isn't installed"));

    ExportOptions options;
    options.file = juce::File (folder.path.string()).getChildFile ("song.wav");
    const auto refused = Export::create (session.project(), options);
    REQUIRE_FALSE (refused);
    CHECK (contains (refused.error().message, "Tones isn't installed"));
    options.allowMissingSamples = true;
    CHECK (Export::create (session.project(), options));

    // A file of its own takes the sound's place.
    folder.write ("own/A4.wav", tones::wav (tones::tone (440, 0.5)));
    const auto own = folder.write ("own/own.sfz", "<region> sample=A4.wav").string();
    run ("d1.file = '" + own + "'");
    CHECK (projectfile::missingSounds (session.project()).empty());
}
