#include "library/Catalog.h"
#include "commands/PresetSound.h"
#include "commands/SoundUse.h"
#include "library/SoundKinds.h"
#include "sampled/Packs.h"
#include <catch2/catch_test_macros.hpp>
#include <set>

using namespace daw;
using library::Catalog;

namespace
{
/** The ids of the first ten, or all if there are fewer. */
std::vector<library::SoundEntry> firstTen (std::string_view query)
{
    auto found = Catalog::get().search (query);
    if (found.size() > 10) found.resize (10);
    return found;
}
}

TEST_CASE ("a search shows sounds of the right kind first", "[catalog]")
{
    const auto check = [] (std::string_view query, std::set<std::string> kinds)
    {
        INFO (query);
        const auto found = firstTen (query);
        CHECK (! found.empty());
        for (auto& e : found) { INFO (e.id << ": " << e.kind); CHECK (kinds.contains (e.kind)); CHECK (e.canHear); }
    };

    check ("piano", { "keys" });
    check ("kick", { "drums" });
    check ("warm pad", { "synth" });
    check ("808", { "bass", "drums" });
    check ("strings", { "strings", "synth" });
}

TEST_CASE ("a piano comes before the sounds that only have one in their name", "[catalog]")
{
    const auto found = Catalog::get().search ("piano");
    REQUIRE (! found.empty());
    if (! std::ranges::any_of (found, [] (auto& e) { return e.second == "piano"; })) SKIP ("no sound pack is installed");
    CHECK (found.front().second == "piano");

    for (auto& e : found) if (e.name == "Thumb Piano") CHECK (e.second == "mallet");
}

TEST_CASE ("every sound that is shown as playable can play", "[catalog][slow]")
{
    std::set<std::string> ids;
    int count = 0;

    for (auto& e : Catalog::get().search (""))
    {
        INFO (e.id);
        CHECK (ids.insert (e.id).second);
        CHECK (e.kind != library::effectKind);
        CHECK (e.track.size() > 1);
        if (! e.canHear) { CHECK (! e.whyNot.empty()); continue; }

        const auto preset = Catalog::get().presetOf (e.id);
        REQUIRE (preset);
        auto sound = commands::PresetSound::create (*preset);
        if (! sound) FAIL_CHECK (sound.error().message);
        else
        {
            auto phrase = commands::phraseFor (*preset);
            phrase.seconds = std::min (phrase.seconds, 1.0);            // a second is enough to hear something
            const auto audio = sound->play (phrase);
            float peak = 0;
            for (float x : audio.left) peak = std::max (peak, std::abs (x));
            for (float x : audio.right) peak = std::max (peak, std::abs (x));
            CHECK (peak > 0.001f);
            ++count;
        }
    }

    WARN (count << " sounds played");
    CHECK (count > 300);
}

TEST_CASE ("the catalog finds a sound by id, by name and by its neighbors", "[catalog]")
{
    auto& catalog = Catalog::get();
    const auto bell = catalog.choose ("glass bell");
    REQUIRE (bell);
    CHECK (bell->id == "wavetable/Glass Bell");
    CHECK (catalog.find ("wavetable/Glass Bell")->name == "Glass Bell");
    CHECK_FALSE (catalog.find ("nothing/Glass Bell"));
    CHECK (catalog.choose ("wavetable")->id == "wavetable");

    const auto wrong = catalog.choose ("Glass Bel");
    REQUIRE_FALSE (wrong);
    CHECK (wrong.error().message.find ("there is no sound") != std::string::npos);

    const auto beside = catalog.neighbors (bell->id);
    CHECK (std::ranges::count (beside, bell->id, &library::SoundEntry::id) == 1);
    CHECK (std::ranges::all_of (beside, [] (auto& e) { return e.kind == "keys"; }));
    CHECK (catalog.keyNames (bell->id).empty());
}

TEST_CASE ("a kit names its drums", "[catalog][sampled]")
{
    const auto drums = Catalog::get().search ("", "drums");
    const auto kit = std::ranges::find (drums, library::SoundEntry::Type::kit, &library::SoundEntry::type);
    if (kit == drums.end()) SKIP ("no sound pack is installed");
    INFO (kit->id);
    const auto names = Catalog::get().keyNames (kit->id);
    CHECK (names.contains (36));
    CHECK (names.size() > 3);
}

TEST_CASE ("the kits that the application makes itself are complete sounds", "[catalog]")
{
    const auto drums = Catalog::get().search ("", "drums");
    int count = 0;
    for (auto& e : drums)
    {
        if (! e.id.starts_with ("kit/")) continue;
        INFO (e.id);
        ++count;
        CHECK (e.type == library::SoundEntry::Type::kit);
        CHECK (e.track == "Drums");
        CHECK (e.root == 36);
        CHECK (Catalog::get().keyNames (e.id).at (42) == "closed hat");
    }

    CHECK (count >= 12);
    for (auto* style : { "hiphop", "trap", "house", "techno", "drill", "lofi", "dnb", "pop", "funk", "80s", "latin", "experimental" })
    {
        INFO (style);
        const auto found = Catalog::get().search (std::string (style) + " kit", "drums");
        CHECK (std::ranges::any_of (found, [] (auto& e) { return e.id.starts_with ("kit/"); }));
    }
}

TEST_CASE ("the catalog as text says what a script needs to know", "[catalog]")
{
    const auto bells = commands::listCatalog ("'glass bell', kind=keys");
    REQUIRE (bells);
    CHECK (bells->starts_with ("\"Glass Bell\" keys, bell"));

    const auto everything = commands::listCatalog ("");
    REQUIRE (everything);
    CHECK (everything->find ("page=2) has more") != std::string::npos);
    CHECK (commands::listCatalog ("page=2")->find (", page 2 of ") != std::string::npos);

    CHECK (commands::listCatalog ("'glass qqxyz'")->starts_with ("no sound has all of these words; closest:"));
    const auto wrong = commands::listCatalog ("kind=pianos");
    REQUIRE_FALSE (wrong);
    CHECK (wrong.error().message.find ("keys") != std::string::npos);
}

TEST_CASE ("a new plugin is in the list as soon as it is known", "[catalog][plugins]")
{
    library::SoundEntry plugin;
    plugin.type = library::SoundEntry::Type::plugin;
    plugin.id = "Some-Plugin-1";
    plugin.name = plugin.track = "Qqxyz Organ";
    plugin.kind = "synth";
    plugin.words = { "Maker" };
    auto& catalog = Catalog::get();
    catalog.setPlugins ({ plugin });
    CHECK (catalog.search ("qqxyz maker").size() == 1);
    CHECK (catalog.choose ("qqxyz organ")->id == plugin.id);
    CHECK_FALSE (catalog.presetOf (plugin.id));
    catalog.setPlugins ({});
    CHECK (catalog.search ("qqxyz").empty());
}
