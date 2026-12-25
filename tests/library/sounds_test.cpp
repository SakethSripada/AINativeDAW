#include "EngineFixture.h"
#include "commands/Query.h"
#include "library/SoundLibrary.h"

using namespace daw;
using namespace daw::library;

namespace
{
struct SoundsFixture : test::EngineFixture
{
    juce::File root = juce::File::createTempFile ("sounds"), pack = root.getChildFile ("Night Pack"), secret = root.getChildFile ("Secret"), cache = root.getChildFile ("cache");
    commands::Session session { newProject() };
    std::unique_ptr<SoundLibrary> sounds = std::make_unique<SoundLibrary> (cache);

    SoundsFixture()
    {
        for (auto* name : { "Kicks/kick_dusty_01.wav", "Kicks/kick_dusty_02.wav", "Kicks/Punchy 808 Kick.wav", "Hats/HiHat Open 3.wav", "Loops/chop_Fm_142.wav", "Loops/Drum break 90 bpm.wav" }) add (pack, name);
        add (secret, "kick_private.wav");
    }

    ~SoundsFixture()    { sounds.reset(); root.deleteRecursively(); }

    static juce::File add (const juce::File& folder, const juce::String& name, int samples = 4410)
    {
        const auto file = folder.getChildFile (name);
        REQUIRE (file.getParentDirectory().createDirectory());
        test::writeConstant (file, 0.5f, samples);
        return file;
    }

    void read (std::vector<SoundLibrary::Folder> folders)
    {
        sounds->setFolders (std::move (folders));
        sounds->waitUntilRead();
    }

    juce::StringArray names (SoundQuery q)
    {
        juce::StringArray list;
        for (auto* s : search (*sounds->index(), q).sounds) list.add (s->name);
        return list;
    }

    std::string ask (const std::string& query, std::function<bool (const juce::File&)> mayUse = {})
    {
        commands::ReadOptions options;
        options.sounds = sounds.get();
        options.mayUseFile = std::move (mayUse);
        const auto text = commands::read (session, query, options);
        return text ? *text : "error: " + text.error().message;
    }
};

bool contains (const std::string& text, const std::string& part)    { return text.find (part) != std::string::npos; }
}

TEST_CASE ("names and folders say what a sound is", "[sounds]")
{
    struct { const char* path; const char* type; double tempo; const char* key; bool isLoop; } const cases[]
    {
        { "Pack/Kicks/01",                      "kick",     0,   "",    false },
        { "Pack/kick_dusty_03",                 "kick",     0,   "",    false },
        { "Pack/Drums/HiHat Open 3",            "open hat", 0,   "",    false },
        { "Pack/Open Hats/x7",                  "open hat", 0,   "",    false },
        { "Pack/Kicks/808 Kick",                "kick",     0,   "",    false },
        { "Pack/808s/Glide C",                  "808",      0,   "",    false },
        { "Pack/808s/Glide C#",                 "808",      0,   "C#",  false },
        { "Pack/chop_Fm_142",                   "",         142, "Fm",  true },
        { "Pack/Guitar Loops/warm 85 Bb maj",   "guitar",   85,  "Bb",  true },
        { "Pack/Vocals/Take A",                 "vocal",    0,   "",    false },
        { "Pack/Snare 142",                     "snare",    0,   "",    false },    // it only counts
        { "Pack 2020/Pads/Air_Dmin",            "pad",      0,   "Dm",  false },
        { "Pack/DrumLoop120BPM",                "drums",    120, "",    true },
        { "Pack/Hatred",                        "",         0,   "",    false },
        { "Loops/Drums/Drum and Bass Beat 174bpm", "drums", 174, "",    true },
        { "Loops/Drum n Bass Pad 174bpm Cm",    "pad",      174, "Cm",  true },
    };

    for (auto& c : cases)
    {
        INFO (c.path);
        const auto facts = factsFrom (c.path);
        CHECK (facts.type == c.type);
        CHECK (facts.tempo.value_or (0) == c.tempo);
        CHECK ((facts.key ? facts.key->toText() : juce::String()) == (juce::String (c.key).isEmpty() ? juce::String() : MusicalKey::parse (c.key)->toText()));
        CHECK (facts.isLoop == c.isLoop);
    }
}

TEST_CASE_METHOD (SoundsFixture, "sounds are found by words, type, tempo and key", "[sounds]")
{
    read ({ { pack } });
    REQUIRE (sounds->index()->isComplete);
    REQUIRE (sounds->index()->sounds.size() == 6);

    CHECK (names ({ "dusty kick" }) == juce::StringArray ("kick_dusty_01", "kick_dusty_02"));
    CHECK (names ({ "kick" })[0] == "kick_dusty_01");
    CHECK (names ({ "night hats" }) == juce::StringArray ("HiHat Open 3"));
    CHECK (names ({ {}, "kick" }).size() == 3);
    CHECK (names ({ {}, "loop" }).size() == 2);
    CHECK (names ({ {}, "one shot" }).size() == 4);
    CHECK (names ({ {}, {}, juce::Range<double> (80, 100) }) == juce::StringArray ("Drum break 90 bpm"));
    CHECK (names ({ {}, {}, {}, MusicalKey::parse ("Fm") }) == juce::StringArray ("chop_Fm_142"));
    CHECK (names ({ {}, {}, {}, MusicalKey::parse ("F") }).isEmpty());

    const auto found = search (*sounds->index(), { "dusty kik" });
    CHECK (found.sounds.size() == 2);
    CHECK (found.instead == "dusty kick");
    CHECK (search (*sounds->index(), { "xylophone" }).sounds.empty());

    CHECK (sounds->index()->sounds[0].seconds > 0.09);
    CHECK (commonFacts (search (*sounds->index(), {}).sounds, 1).types == std::vector<std::string> { "kick" });
}

TEST_CASE_METHOD (SoundsFixture, "the library notices files that came, went and changed", "[sounds]")
{
    read ({ { pack } });
    CHECK (cache.existsAsFile());

    sounds = std::make_unique<SoundLibrary> (cache);
    REQUIRE (pack.getChildFile ("Kicks/kick_dusty_01.wav").deleteFile());
    REQUIRE (pack.getChildFile ("Kicks/kick_dusty_02.wav").deleteFile());
    const auto longer = add (pack, "Kicks/kick_dusty_02.wav", 44100);
    REQUIRE (longer.setLastModificationTime (juce::Time::getCurrentTime() + juce::RelativeTime::seconds (10)));
    add (pack, "Kicks/new.wav");
    REQUIRE (pack.getChildFile ("Kicks/broken.wav").replaceWithText ("not audio"));

    read ({ { pack } });
    CHECK (names ({ {}, "kick" }).joinIntoString (",") == "broken,kick_dusty_02,new,Punchy 808 Kick");
    for (auto& s : sounds->index()->sounds)
    {
        if (s.name == "kick_dusty_02") CHECK (s.seconds == 1.0);
        if (s.name == "broken") CHECK (s.seconds == 0.0);
    }

    // A folder inside another is listed once.
    read ({ { pack }, { pack.getChildFile ("Kicks") } });
    CHECK (sounds->index()->sounds.size() == 7);
}

TEST_CASE_METHOD (SoundsFixture, "agents find only what they may use", "[sounds]")
{
    CHECK (contains (ask ("library('kick')"), "hasn't added any"));
    read ({ { pack, true }, { secret } });
    CHECK (contains (ask ("library('kick')"), "private"));

    const auto mayUse = [this] (const juce::File& f) { return f == pack || f.isAChildOf (pack); };
    const auto all = ask ("library()", mayUse);
    CHECK (contains (all, "kick_dusty_01.wav\" kick 0.10s"));
    CHECK (contains (all, "chop_Fm_142.wav\" loop 142bpm Fm"));
    CHECK_FALSE (contains (all, "rivate"));
    CHECK (contains (ask ("library('private')", mayUse), "no sound fits"));
    CHECK (contains (ask ("library('privat')", mayUse), "no sound fits"));             // nor is it suggested
    CHECK (contains (ask ("library('dusty kik')", mayUse), "found \"dusty kick\" instead"));
    CHECK (contains (ask ("library(type=loop, tempo=80..100)", mayUse), "Drum break"));
    CHECK (contains (ask ("library('kick')", [] (const juce::File&) { return false; }), "hasn't let agents"));

    CHECK (contains (ask ("library(type=banjo)"), "error: 'banjo' is not a type"));
    CHECK (contains (ask ("library(tempo=fast)"), "error: 'fast' is not a tempo"));
    CHECK (contains (ask ("library(key=H)"), "error: 'H' is not a key"));
    CHECK (contains (ask ("library(mood=dark)"), "error: the library can't be searched by mood"));

   #if ! JUCE_WINDOWS
    REQUIRE (secret.getChildFile ("kick_private.wav").createSymbolicLink (pack.getChildFile ("Kicks/linked.wav"), true));
    sounds->readAgain();
    sounds->waitUntilRead();
    CHECK (contains (ask ("library('linked')"), "linked.wav"));
    CHECK (contains (ask ("library('linked')", [&] (const juce::File& f) { return mayUse (f) && ! f.isSymbolicLink(); }), "no sound fits"));
   #endif
}

TEST_CASE ("searching a large library takes no time", "[sounds]")
{
    SoundIndex index;
    index.folders = { juce::File::getCurrentWorkingDirectory() };
    constexpr const char* names[] { "kick_dusty_", "Snare Tight ", "hat closed ", "Vocal chop Fm ", "guitar loop 90 bpm " };

    for (int i = 0; i < 60000; ++i)
    {
        Sound s;
        s.name = names[i % 5] + juce::String (i);
        s.text = (s.name + "\nproducer pack " + juce::String (i % 300) + "/one shots").toLowerCase().toStdString();
        s.facts = factsFrom (s.name);
        index.sounds.push_back (std::move (s));
    }

    const auto milliseconds = [&] (const char* words)
    {
        const auto start = juce::Time::getMillisecondCounterHiRes();
        CHECK (! search (index, { words }).sounds.empty());
        return juce::Time::getMillisecondCounterHiRes() - start;
    };

    // Ten times more than it takes, so that a busy computer doesn't fail it.
    CHECK (milliseconds ("dusty 77") < 50);
    CHECK (milliseconds ("dusty kik") < 200);
}
