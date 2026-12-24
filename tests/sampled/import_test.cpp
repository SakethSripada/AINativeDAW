#include "TestSounds.h"
#include "dsp/core/Random.h"
#include "sampled/Engine.h"
#include "sampled/FileImport.h"
#include "sampled/SoundFont.h"
#include <catch2/catch_test_macros.hpp>
#include <map>

using namespace daw;
using namespace daw::sampled;
using namespace daw::sampled::test;

namespace
{
std::string le (long long value, int bytes)     { std::string s; for (int i = 0; i < bytes; ++i) s += (char) (value >> (8 * i)); return s; }
std::string name (std::string text, std::size_t length = 20) { text.resize (length); return text; }
std::string chunk (const std::string& id, const std::string& data) { return id + le ((long long) data.size(), 4) + data + (data.size() % 2 ? std::string (1, '\0') : ""); }
std::string set (int generator, int amount)     { return le (generator, 2) + le (amount, 2); }

/** One piano of two samples, one of them looped, and a kit that plays the same samples. */
std::string smallFont()
{
    std::string audio;
    for (float x : tone (440, 1)) audio += le (std::lround (x * 20000), 2);
    for (float x : tone (880, 1)) audio += le (std::lround (x * 20000), 2);

    const auto sample = [] (const char* n, int start, int key) { return name (n) + le (start, 4) + le (start + 48000, 4) + le (start + 4800, 4) + le (start + 43200, 4) + le (48000, 4) + le (key, 1) + le (0, 1) + le (0, 2) + le (1, 2); };
    const auto preset = [] (const char* n, int program, int bank, int bag) { return name (n) + le (program, 2) + le (bank, 2) + le (bag, 2) + le (0, 12); };

    // Instrument 0: a zone for all, then a low and a high one. Instrument 1: one zone.
    const std::string igen = set (54, 1) + set (38, 0) + set (43, 0 | 72 << 8) + set (53, 0) + set (43, 73 | 127 << 8) + set (48, 100) + set (53, 1) + set (43, 36 | 36 << 8) + set (53, 0);
    const std::string ibag = le (0, 4) + le (2, 4) + le (4, 4) + le (7, 4) + le (9, 4);
    const std::string pgen = set (17, 250) + set (41, 0) + set (41, 1);
    return "RIFF" + le (0, 4) + "sfbk" + chunk ("LIST", "INFO" + chunk ("INAM", "Small") + chunk ("ICOP", "Nobody"))
             + chunk ("LIST", "sdta" + chunk ("smpl", audio))
             + chunk ("LIST", "pdta" + chunk ("phdr", preset ("Piano", 0, 0, 0) + preset ("Kit: 1/2", 0, 128, 1) + preset ("EOP", 0, 0, 2))
                                     + chunk ("pbag", le (0, 4) + le (2, 4) + le (3, 4)) + chunk ("pgen", pgen + set (0, 0)) + chunk ("inst", name ("Low and high") + le (0, 2) + name ("Hit") + le (3, 2) + name ("EOI") + le (4, 2))
                                     + chunk ("ibag", ibag) + chunk ("igen", igen + set (0, 0)) + chunk ("shdr", sample ("Low", 0, 69) + sample ("High", 48000, 81) + sample ("EOS", 0, 0)));
}

Result<Pack> convert (const Folder& folder, const std::string& font)
{
    const auto file = folder.write ("font.sf2", font);
    auto pack = PackWriter::create (folder.path / "packs", "Small", true);
    REQUIRE (pack);
    if (const auto count = addSoundFont (*pack, file); ! count) return count.error();
    pack->add (Credit { "Small", "Nobody", "CC0-1.0", {}, {} }, "ABOUT.txt");
    if (const auto id = pack->finish(); ! id) return id.error();
    return readPack (folder.path / "packs" / "Small");
}
}

TEST_CASE ("A SoundFont becomes a pack", "[sampled]")
{
    const Folder folder ("font");
    const auto pack = convert (folder, smallFont());
    REQUIRE (pack);
    REQUIRE (pack->sounds.size() == 2);
    CHECK (pack->sounds[0].name == "Piano");
    CHECK (pack->sounds[0].category == "keys");
    CHECK (pack->sounds[1].name == "Kit 1 2");
    CHECK (pack->sounds[1].category == "drums");

    const auto piano = readSfz (pack->sounds[0].file, pack->sounds[0].folder);
    REQUIRE (piano);
    CHECK (piano->numRegions == 2);
    CHECK (piano->lowestKey == 0);
    CHECK (piano->highestKey == 127);
    CHECK (piano->text.find ("pan=50") != std::string::npos);
    CHECK (piano->text.find ("volume=-4") != std::string::npos);
    CHECK (piano->text.find ("loop_start=4800\nloop_end=43199") != std::string::npos);
    CHECK (Engine::load (std::make_shared<const SfzSound> (*piano)));
    CHECK_FALSE (std::filesystem::exists (folder.path / "packs" / "Small.unfinished"));
}

TEST_CASE ("A SoundFont that is damaged or made to do harm is refused or read as far as it goes", "[sampled]")
{
    const Folder folder ("badfont");
    const auto good = smallFont();
    const auto tables = good.find ("phdr");
    dsp::Random random (5);
    int converted = 0;

    for (int round = 0; round < 1500; ++round)
    {
        auto font = good;
        if (round % 10 == 0) font.resize (random.bits() % font.size());

        // Mostly in the tables, because any number is right for audio.
        for (int i = 0; i < 1 + round % 6 && font.size() > tables + 8; ++i)
            font[tables + random.bits() % (font.size() - tables)] = (char) (random.bits() % 3 == 0 ? 0xff : random.bits());

        const auto file = folder.write ("font.sf2", font);
        auto pack = PackWriter::create (folder.path / "packs", "Bad", true);
        REQUIRE (pack);
        if (! addSoundFont (*pack, file)) continue;
        pack->add (Credit {}, "ABOUT.txt");
        const auto id = pack->finish();
        REQUIRE (id);
        const auto made = readPack (folder.path / "packs" / "Bad");
        REQUIRE (made);
        ++converted;

        if (round % 20 == 1)
            for (auto& sound : made->sounds)
                if (auto text = readSfz (sound.file, sound.folder)) (void) Engine::load (std::make_shared<const SfzSound> (std::move (*text)));
    }

    CHECK (converted > 500);
}

TEST_CASE ("A file's name says where it belongs", "[sampled]")
{
    const auto check = [] (const char* text, int key, int loudness, int repeat)
    {
        const auto parts = partsOfName (text);
        INFO (text);
        CHECK (parts.key.value_or (-1) == key);
        CHECK (parts.loudness == loudness);
        CHECK (parts.repeat == repeat);
    };

    check ("Piano_C#4_mf_rr2", 61, 6, 2);
    check ("Kalimba A3", 57, 0, 0);
    check ("Harp Bb2 vl3", 46, 3, 0);
    check ("bass C-1 ff", 0, 8, 0);
    check ("Big Kick 01", -1, 0, 0);
    check ("snare hard", -1, 7, 0);
}

TEST_CASE ("Several files make one instrument", "[sampled]")
{
    const Folder folder ("files");
    const auto a = folder.write ("Bell C4 soft.wav", wav (tone (261.6, 0.2))), b = folder.write ("Bell C4 loud.wav", wav (tone (261.6, 0.2))),
               c = folder.write ("Bell G4.wav", wav (tone (392, 0.2))), hit = folder.write ("Clap.wav", wav (tone (100, 0.1))), heard = folder.write ("x.wav", wav (tone (523, 0.1)));
    auto pack = PackWriter::create (folder.path / "packs", "My: Bell", false);
    REQUIRE (pack);
    REQUIRE (addFiles (*pack, "My Bell", { { a, {} }, { b, 40 }, { c, {} }, { hit, {} }, { heard, 72 } }));
    REQUIRE (pack->finish());

    const auto made = readPack (folder.path / "packs" / "My Bell");
    REQUIRE (made);
    const auto sound = readSfz (made->sounds.at (0).file, made->folder);
    REQUIRE (sound);
    CHECK (sound->numRegions == 5);
    CHECK (sound->text.find ("lokey=48\nhikey=63\npitch_keycenter=60\nlovel=0\nhivel=63") != std::string::npos);
    CHECK (sound->text.find ("lokey=70\nhikey=84\npitch_keycenter=72") != std::string::npos);
    CHECK (sound->text.find ("key=36\nloop_mode=one_shot") != std::string::npos);
    CHECK_FALSE (PackWriter::create (folder.path / "packs", "My Bell", false));
}
