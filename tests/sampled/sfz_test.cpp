#include "TestSounds.h"
#include "dsp/core/Random.h"
#include "sampled/Engine.h"
#include "sampled/PackWriter.h"
#include "sampled/Packs.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::sampled;
using namespace daw::sampled::test;

namespace
{
Result<SfzSound> read (const Folder& folder, const std::string& text)
{
    return readSfzText (text, folder.path / "Test.sfz", folder.path);
}

std::string problem (const Folder& folder, const std::string& text)
{
    const auto sound = read (folder, text);
    return sound ? std::string() : sound.error().message;
}
}

TEST_CASE ("An SFZ file is written out without includes and macros", "[sampled]")
{
    const Folder folder ("sfz");
    folder.write ("My Samples/a 1.wav", "x");
    folder.write ("more.sfz", "lovel=1 hivel=$TOP // the rest\n");

    const auto sound = read (folder, "/* a comment */ <control> default_path=My Samples\\ label_cc21=Room mic set_cc21=127\n"
                                     "#define $TOP 64 #define $KEY c4\r\n"
                                     "<group>key=$KEY ampeg_release=1.5<region>sample=A 1.wav volume=-3\n#include \"more.sfz\"\n<sample>name=x data=yz");
    REQUIRE (sound);
    CHECK (sound->text == "<control>\nlabel_cc21=Room mic\nset_cc21=127\n<group>\nkey=c4\nampeg_release=1.5\n<region>\n"
                          "sample=My Samples/a 1.wav\nvolume=-3\nlovel=1\nhivel=64\n");
    CHECK (sound->numRegions == 1);
    CHECK (sound->lowestKey == 60);
    CHECK (sound->highestKey == 60);
    CHECK (sound->longestRelease == 1.5f);
    REQUIRE (sound->controls.size() == 1);
    CHECK (sound->controls[0].name == "Room mic");
    CHECK (sound->controls[0].start == 1);
    CHECK (sound->samples.size() == 1);
}

TEST_CASE ("An SFZ file can't reach out of its folder", "[sampled]")
{
    const Folder outer ("outer");
    outer.write ("secret.wav", "x");
    outer.write ("inside/a.wav", "x");
    const Folder& folder = outer;
    const auto inside = folder.path / "inside";
    const auto check = [&] (const std::string& text) { const auto s = readSfzText (text, inside / "Test.sfz", inside); return s ? std::string() : s.error().message; };

    CHECK (check ("<region> sample=a.wav").empty());
    CHECK (check ("<region> sample=../secret.wav").find ("outside") != std::string::npos);
    CHECK (check ("<region> sample=x\\..\\..\\secret.wav").find ("outside") != std::string::npos);
    CHECK (check ("<region> sample=/etc/passwd").find ("outside") != std::string::npos);
    CHECK (check ("#include \"../secret.wav\"\n<region> sample=a.wav").find ("outside") != std::string::npos);
    CHECK (check ("<region> sample=b.wav") == "the file b.wav is missing");

    std::error_code problem;
    std::filesystem::create_symlink (folder.path / "secret.wav", inside / "link.wav", problem);
    if (! problem) CHECK (check ("<region> sample=link.wav").find ("outside") != std::string::npos);
}

TEST_CASE ("An SFZ file that would never end is refused", "[sampled]")
{
    const Folder folder ("endless");
    folder.write ("a.wav", "x");
    folder.write ("self.sfz", "#include \"self.sfz\"\n#include \"self.sfz\"");
    CHECK (problem (folder, "#include \"self.sfz\"").find ("without end") != std::string::npos);

    std::string many;
    for (int i = 0; i < 30000; ++i) many += "<region> sample=*sine\n";
    CHECK (problem (folder, many).find ("more than") != std::string::npos);

    // A macro is replaced once, so it can't grow out of itself.
    CHECK (problem (folder, "#define $A $A$A$A$A\n<region> sample=*sine label=$A").empty());
    CHECK (problem (folder, "nothing at all") == "there is no sound in it");
}

TEST_CASE ("The player survives files that make no sense", "[sampled]")
{
    const Folder folder ("nonsense");
    folder.write ("tone.wav", wav (tone (440, 0.3)));
    folder.write ("short.wav", wav (tone (440, 0.0001)));
    folder.write ("broken.wav", wav (tone (440, 0.3)).substr (0, 40));
    folder.write ("noise.wav", std::string (5000, '\x7f'));

    const std::vector<std::string> names { "key", "lokey", "hikey", "lovel", "hivel", "pitch_keycenter", "tune", "transpose", "volume", "amplitude", "pan", "width", "offset",
        "end", "loop_start", "loop_end", "loop_mode", "loop_crossfade", "delay", "ampeg_attack", "ampeg_hold", "ampeg_decay", "ampeg_sustain", "ampeg_release", "cutoff", "resonance",
        "fil_type", "seq_length", "seq_position", "trigger", "group", "off_by", "off_mode", "polyphony", "note_polyphony", "sw_lokey", "sw_hikey", "sw_last", "sw_default", "pitch_keytrack",
        "amp_veltrack", "rt_decay", "lfo01_freq", "lfo01_pitch", "eg01_time1", "eg01_level1", "eg01_ampeg", "oscillator", "oscillator_multi", "eq1_gain", "eq1_freq", "direction", "count", "bend_up", "delay_random" };
    const std::vector<std::string> values { "0", "1", "-1", "127", "128", "60", "c4", "99999999999", "-99999999999", "1e30", "-1e30", "nan", "inf", "0.0000001", "loop_continuous",
        "loop_sustain", "one_shot", "release", "release_key", "first", "legato", "lpf_2p", "comb", "on", "reverse", "", "\xff\xfe", "fast", "3" };
    dsp::Random random (11);
    const auto pick = [&] (auto& list) { return list[random.bits() % list.size()]; };
    int played = 0;

    for (int round = 0; round < 300; ++round)
    {
        std::string text = round % 5 == 0 ? "<control> note_offset=" + pick (values) + " set_cc1=" + pick (values) + "\n" : "";
        const std::vector<std::string> samples { "tone.wav", "short.wav", "broken.wav", "noise.wav", "*sine", "*noise", "*silence", "*nothing", "tone.wav" };
        for (int region = 0; region < 6; ++region)
        {
            text += "<region> sample=" + pick (samples) + "\n";
            for (int i = 0; i < 6; ++i) text += pick (names) + (random.bits() % 9 == 0 ? "_oncc1" : "") + "=" + pick (values) + "\n";
        }

        auto sound = read (folder, text);
        REQUIRE (sound);
        auto engine = Engine::load (std::make_shared<const SfzSound> (std::move (*sound)));
        if (! engine) continue;
        ++played;
        (*engine)->prepare (48000, true, 16);
        float left[Engine::blockSize], right[Engine::blockSize];

        for (int i = 0; i < 200; ++i)
        {
            Engine::Note note;
            note.id = i + 1;
            note.key = 40 + i * 7 % 50;
            if (i % 5 == 0) (*engine)->start (note, i % 64);
            note.id = i - 9;
            note.key = 40 + (i - 10) * 7 % 50;
            if (i >= 10 && i % 5 == 0) (*engine)->end (note, 63);
            if (i % 17 == 0) (*engine)->setController (1, random.unipolar(), 3);
            (*engine)->setShape ({});
            (*engine)->render (left, right);
        }
    }

    CHECK (played > 100);
}

TEST_CASE ("Packs are found with their credits, and wrong ones left out", "[sampled]")
{
    const Folder folder ("packs");
    writeTonePack (folder);
    folder.write ("bad/pack.json", "{ \"sounds\": [ { \"name\": \"x\", \"file\": \"../tones/Tones.sfz\" } ] }");
    folder.write ("worse/pack.json", "[[[[");
    folder.write ("odd/pack.json", "{ \"name\": 3, \"sounds\": { }, \"credits\": 7 }");
    setPackFolder (folder.path);

    const auto packs = installedPacks();
    REQUIRE (packs.size() == 2);
    CHECK (packs[0].name == "Tones");
    CHECK (packs[0].sounds[0].id == "tones/Tones");
    CHECK (packs[1].name == "odd");
    CHECK (readPack (folder.path / "bad").error().message.find ("outside") != std::string::npos);
    CHECK (listSounds ("sine") == "'tones/Tones': keys, pure sine");
    CHECK (listSounds ("violin") == "no installed sound has these words");
    CHECK (creditsText().find ("Tones by Nobody, CC0-1.0") != std::string::npos);
    setPackFolder ({});
}

TEST_CASE ("The application's packs and a person's own are read together, and only the own ones can be written", "[sampled]")
{
    const Folder application ("application-packs"), own ("own-packs");
    const auto packOf = [] (const std::string& first, const std::string& second)
    {
        return R"({ "name": "Tones", "sounds": [ { "name": ")" + first + R"(", "file": "Tones.sfz", "category": "keys", "rough": true }, { "name": ")" + second + R"(", "file": "Tones.sfz", "category": "keys" } ],
                    "credits": [ { "work": "Tones", "author": "Somebody", "license": "MIT", "licenseFile": "LICENCE.txt" } ] })";
    };
    writeTonePack (application);
    writeTonePack (own);
    application.write ("tones/pack.json", packOf ("Rusty", "Clear"));
    own.write ("tones/pack.json", packOf ("Clear", "Dropped"));
    std::filesystem::copy (own.path / "tones", own.path / "mine", std::filesystem::copy_options::recursive);
    setPackFolder (own.path);
    setApplicationPackFolder (application.path);

    const auto packs = installedPacks();
    REQUIRE (packs.size() == 2);
    const auto& tones = packs[0].id == "tones" ? packs[0] : packs[1];
    CHECK (tones.folder == application.path / "tones");
    CHECK (tones.credits[0].licence == "MIT");

    // An older copy still has what the application's pack no longer does, and projects may use it.
    CHECK (findSound ("tones/Clear")->folder == application.path / "tones");
    CHECK (findSound ("tones/Dropped")->folder == own.path / "tones");
    CHECK (findSound ("tones/Nothing").error().message == "the sound pack Tones has no Nothing");
    CHECK (searchSounds ("tones/").size() == 2);
    CHECK (searchSounds ("tones/").back().name == "Rusty");
    CHECK (listSounds ("rusty") == "'tones/Rusty': keys, less polished");

    CHECK (packFolder() == own.path);
    CHECK_FALSE (PackWriter::create (packFolder(), "tones", true));
    CHECK (PackWriter::create (packFolder(), "mine", true));

    setApplicationPackFolder ({});
    CHECK (installedPacks().size() == 2);
    CHECK (findSound ("tones/Dropped"));
    setPackFolder ({});
}

TEST_CASE ("Packs that came with the application are beside the program or in its bundle", "[sampled]")
{
    const Folder folder ("application");
    CHECK (packsThatCameWith (folder.path / "program").empty());
    folder.write ("Contents/Resources/Sounds/tones/pack.json", "{}");
    CHECK (packsThatCameWith (folder.path / "Contents" / "MacOS" / "program") == folder.path / "Contents" / "Resources" / "Sounds");
    folder.write ("Sounds/tones/pack.json", "{}");
    CHECK (packsThatCameWith (folder.path / "program") == folder.path / "Sounds");
}

TEST_CASE ("A pack is read once, and again when it has changed", "[sampled]")
{
    const Folder folder ("kept-packs");
    writeTonePack (folder);
    setPackFolder (folder.path);
    REQUIRE (findSound ("tones/Tones"));

    // The recording's file isn't looked for again, which shows that nothing was read.
    std::filesystem::remove (folder.path / "tones" / "Tones.sfz");
    CHECK (findSound ("tones/Tones"));
    folder.write ("tones/Other.sfz", "<region> sample=*sine");
    folder.write ("tones/pack.json", R"({ "name": "Tones", "sounds": [ { "name": "Other", "file": "Other.sfz" } ] })");
    CHECK (findSound ("tones/Other"));
    CHECK_FALSE (findSound ("tones/Tones"));
    std::filesystem::remove_all (folder.path / "tones");
    CHECK (installedPacks().empty());
    setPackFolder ({});
}
