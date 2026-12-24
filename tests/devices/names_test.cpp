#include "devices/Catalog.h"
#include <catch2/catch_test_macros.hpp>
#include <map>
#include <set>

TEST_CASE ("devices are listed by category, instruments first", "[devices]")
{
    std::set<std::string_view> names, categories;
    std::string_view category;
    bool hadEffect = false;

    for (auto& type : daw::devices::catalog())
    {
        if (type.description == "Test") continue;
        INFO (type.id);
        const auto device = type.create();
        CHECK (type.name == device->name());
        CHECK (names.insert (type.name).second);
        CHECK (! type.searchWords.empty());
        CHECK (! (device->isInstrument() && hadEffect));
        hadEffect = ! device->isInstrument();

        if (std::exchange (category, type.category) != type.category) CHECK (categories.insert (type.category).second);
    }
}

/** Scripts and agents reuse what they learned on one device, so a parameter that means the
    same has the same id and the same unit on all of them. */
TEST_CASE ("parameter ids are consistent between devices", "[devices]")
{
    const std::set<std::string_view> abbreviations { "out", "in", "reso", "thresh", "amt", "vol", "freqency", "res", "atk", "rel", "dec", "sus", "mod", "fb" };
    std::map<std::string, std::pair<daw::dsp::Unit, std::string>> units;

    for (auto& type : daw::devices::catalog())
    {
        if (type.description == "Test") continue;           // other tests in this process add some
        const auto device = type.create();
        std::set<std::string_view> seen;

        for (auto& p : device->parameters())
        {
            INFO (type.id << "." << p.id);
            CHECK (seen.insert (p.id).second);
            CHECK (! abbreviations.contains (p.id));
            CHECK (std::islower ((unsigned char) p.id.front()));

            for (auto id : { "output", "mix", "threshold", "lowCut", "highCut", "attack", "release", "level", "pan" })
                if (p.id == id)
                {
                    const auto [known, isNew] = units.try_emplace (std::string (p.id), p.unit, std::string (type.id));
                    INFO ("first seen on " << known->second.second);
                    CHECK (known->second.first == p.unit);
                }
        }

        if (! device->isInstrument()) CHECK (! seen.contains ("level"));
        else                          CHECK (seen.contains ("level"));
    }
}
