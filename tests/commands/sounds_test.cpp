#include "commands/SessionFixture.h"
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
