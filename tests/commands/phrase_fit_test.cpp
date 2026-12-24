#include "commands/PhraseFit.h"
#include "commands/PresetAudition.h"
#include "commands/SessionFixture.h"
#include "library/Catalog.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::commands;
using Catch::Approx;

namespace
{
std::array<double, 12> amountsOf (std::initializer_list<int> pitches)
{
    std::array<double, 12> all {};
    for (int p : pitches) all[(std::size_t) (p % 12)] += 1;
    return all;
}

presets::Preset preset (const char* id)
{
    const auto found = library::Catalog::get().presetOf (id);
    INFO (id);
    REQUIRE (found);
    return *found;
}

struct Song : test::SessionFixture {};
}

TEST_CASE ("the key of a few notes is found when they say enough", "[key]")
{
    CHECK (bestKey (amountsOf ({ 9, 9, 0, 4, 7, 9 }))->toText() == "Am");
    CHECK (bestKey (amountsOf ({ 0, 0, 4, 7, 5, 11 }))->toText() == "C");
    CHECK (bestKey (amountsOf ({ 5, 5, 8, 0, 3, 5 }))->toText() == "Fm");
    CHECK_FALSE (bestKey (amountsOf ({ 9, 9, 4 })));
    CHECK_FALSE (bestKey ({}));
}

TEST_CASE_METHOD (Song, "a phrase goes by the song's key, else by its notes", "[sounds][phrase]")
{
    CHECK_FALSE (fitFor (session.project(), 0).key);
    run ("song.tempo = 90; b = sound.add('Clean 808'); clip.add(b, at=1, len=2bar, notes='A1@1 C2@2 E2@3 G2@4 | A1@1:2')");
    const auto fit = fitFor (session.project(), 0);
    REQUIRE (fit.key);
    CHECK (fit.key->toText() == "Am");
    CHECK (fit.likeWhat == "Bass");
    CHECK (fit.tempo == Approx (90));

    // One note only gives its root, which with its fifth fits in any key that has it.
    run ("clip.delete(c1); clip.add(t1, at=1, len=1bar, notes='A1@1')");
    const auto bare = fitFor (session.project(), 0);
    CHECK_FALSE (bare.key);
    CHECK (bare.root == 9);

    // Drums say nothing about a key.
    run ("clip.delete(c2); d = sound.add('Clean Kick'); clip.add(d, at=1, notes='1 3')");
    CHECK_FALSE (fitFor (session.project(), 0).root);

    run ("song.key = Dm");
    CHECK (fitFor (session.project(), 0).key->toText() == "Dm");
    CHECK (fitFor (session.project(), 0).likeWhat.isEmpty());
}

TEST_CASE ("every phrase stays in the key and tempo it is fitted to", "[sounds][phrase]")
{
    for (auto* id : { "bass808/Clean 808", "wavetable/Glass Bell", "instrument/Soft Night Piano" })
        for (auto* key : { "Am", "F#", "Ebm" })
        {
            INFO (id << " " << key);
            const auto p = preset (id);
            const PhraseFit fit { MusicalKey::parse (key), {}, 90, {} };
            const auto plain = phraseFor (p, PhraseFit()), fitted = phraseFor (p, fit);
            CHECK (fitted.seconds == Approx (plain.seconds * 120 / 90));
            REQUIRE (fitted.notes.size() == plain.notes.size());
            for (std::size_t i = 0; i < fitted.notes.size(); ++i)
            {
                CHECK (fit.key->contains (juce::roundToInt (fitted.notes[i].pitch)));
                CHECK (std::abs (fitted.notes[i].pitch - plain.notes[i].pitch) <= 8);
                CHECK (fitted.notes[i].start == Approx (plain.notes[i].start * 120 / 90));
            }
        }

    // Drums keep their keys.
    const auto kick = preset ("drum/Clean Kick");
    const auto plain = phraseFor (kick, PhraseFit()), fitted = phraseFor (kick, { MusicalKey::parse ("F#"), {}, 120, {} });
    REQUIRE (plain.notes.size() == fitted.notes.size());
    for (std::size_t i = 0; i < plain.notes.size(); ++i) CHECK (plain.notes[i].pitch == fitted.notes[i].pitch);
}

TEST_CASE_METHOD (Song, "the phrase of a sound can be a clip", "[sounds][phrase]")
{
    const PhraseFit fit { MusicalKey::parse ("Am"), {}, 100, {} };
    const auto phrase = phraseFor (preset ("wavetable/Glass Bell"), fit);
    const auto text = textOf (phrase, fit, 4 * notation::ticksPerBeat);
    run ("song.tempo = 100; b = sound.add('Glass Bell'); clip.add(b, at=1, len=8bar, notes='" + text + "')");
    const auto read = fitFor (session.project(), 0);
    REQUIRE (read.key);
    CHECK (semitonesToFit (*read.key, *fit.key) == 0);
}
