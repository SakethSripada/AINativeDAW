#include "library/Catalog.h"
#include "library/KeptSounds.h"
#include "library/SoundSearch.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;
using namespace daw::library;

TEST_CASE ("favorites and the sounds used last survive as text", "[library][kept]")
{
    KeptSounds kept;
    int told = 0;
    struct Counter : KeptSounds::Listener { int& n; explicit Counter (int& c) : n (c) {} void keptSoundsChanged() override { ++n; } } counter { told };
    kept.addListener (&counter);

    kept.setFavorite ("wavetable/Glass Bell", true);
    kept.setFavorite ("/sounds/my \"own\", b\xc3\xa4st.wav", true);
    kept.setFavorite ("wavetable/Glass Bell", true);            // it is one already
    for (int i = 0; i < 30; ++i) kept.noteUse ("sound " + std::to_string (i));
    kept.noteUse ("sound 20");
    CHECK (told == 33);
    CHECK (kept.favorites().size() == 2);
    REQUIRE (kept.recent().size() == KeptSounds::mostRecent);
    CHECK (kept.recent()[0] == "sound 20");
    CHECK (kept.recent()[1] == "sound 29");
    CHECK (std::ranges::count (kept.recent(), "sound 20") == 1);

    KeptSounds next;
    next.read (kept.toText());
    CHECK (next.favorites() == kept.favorites());
    CHECK (next.recent() == kept.recent());

    next.read ("not what it should be");
    CHECK (next.favorites().empty());
    kept.removeListener (&counter);
}

TEST_CASE ("the catalog says which sounds are favorites", "[library][kept]")
{
    auto& catalog = Catalog::get();
    KeptSounds kept;
    kept.setFavorite ("wavetable/Glass Bell", true);
    catalog.setFavorites (kept.favorites());
    REQUIRE (catalog.find ("wavetable/Glass Bell"));
    CHECK (catalog.find ("wavetable/Glass Bell")->isFavorite);
    CHECK (std::ranges::count (catalog.search ({}), true, &SoundEntry::isFavorite) == 1);
    catalog.setFavorites ({});
    CHECK_FALSE (catalog.find ("wavetable/Glass Bell")->isFavorite);
}

TEST_CASE ("a loop says its tempo and length, and a single hit neither", "[library][kept]")
{
    SoundFacts loop;
    loop.isLoop = true;
    loop.tempo = 140;
    const auto named = loopFacts (loop, 4 * 4 * 60.0 / 140);
    REQUIRE (named);
    CHECK (named->tempo == 140);
    CHECK (std::abs (named->beats - 16) < 0.01);

    loop.tempo.reset();
    const auto guessed = loopFacts (loop, 2 * 4 * 60.0 / 92);
    REQUIRE (guessed);
    CHECK (std::abs (guessed->tempo - 92) < 0.01);
    CHECK (guessed->beats == 8);

    CHECK_FALSE (loopFacts (loop, 0));
    CHECK_FALSE (loopFacts ({}, 0.4));
}
