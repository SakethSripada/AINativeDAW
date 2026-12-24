#include "dsp/core/MusicalScale.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <set>

using namespace daw::dsp;

TEST_CASE ("scales know their notes", "[dsp][scales]")
{
    std::set<std::string_view> ids;

    for (const auto& scale : musicalScales())
    {
        INFO (scale.id);
        CHECK (ids.insert (scale.id).second);
        CHECK (scale.contains (60, 60));
        CHECK (scale.size() >= 5);
        CHECK (findScale (scale.id) == &scale);
    }

    const auto& major = *findScale ("major");
    CHECK (major.contains (65, 60));
    CHECK_FALSE (major.contains (66, 60));
    CHECK (major.contains (66, 55));                    // F# in G
    CHECK (major.contains (-1, 60));                    // B, far below
    CHECK (findScale ("nothing") == nullptr);
    CHECK (findScale ("dorian")->contains (9, 0));
    CHECK_FALSE (findScale ("minor")->contains (9, 0));
}

TEST_CASE ("pitches move along a scale", "[dsp][scales]")
{
    const auto& minor = *findScale ("minor");
    CHECK (minor.nearest (61, 60) == 60);               // halfway: the lower one
    CHECK (minor.nearest (64, 60) == 63);
    CHECK (minor.nearest (71, 60) == 70);

    // Thirds above and below in C minor.
    CHECK (minor.stepsFrom (60, 60, 2) == 63);
    CHECK (minor.stepsFrom (63, 60, 2) == 67);
    CHECK (minor.stepsFrom (60, 60, -2) == 56);
    CHECK (minor.stepsFrom (62, 60, 7) == 74);
    CHECK (minor.stepsFrom (62, 60, -15) == 36);
    CHECK (findScale ("minorPentatonic")->stepsFrom (60, 60, 5) == 72);
}

TEST_CASE ("a scale builds the chords of its key", "[dsp][scales]")
{
    const auto& major = *findScale ("major");
    const char* triads[] { "maj", "min", "min", "maj", "maj", "min", "dim" };
    const char* sevenths[] { "maj7", "m7", "m7", "maj7", "7", "m7", "m7b5" };

    for (int degree = 0; degree < 7; ++degree)
    {
        const int pitch = major.stepsFrom (60, 60, degree);
        CHECK (chordInScale (major, 60, pitch, 3).id == triads[degree]);
        CHECK (chordInScale (major, 60, pitch, 4).id == sevenths[degree]);
    }

    CHECK (chordInScale (*findScale ("harmonicMinor"), 60, 60, 4).id == "mMaj7");
    CHECK (chordInScale (major, 60, 64, 5).id.empty());         // a minor chord with a flat ninth has no name here
    CHECK (chordInScale (major, 60, 64, 5).intervals[4] == 13);

    std::set<std::string_view> ids;
    for (const auto& chord : chordShapes())
    {
        CHECK (ids.insert (chord.id).second);
        CHECK (chord.intervals[0] == 0);
        CHECK (std::is_sorted (chord.notes().begin(), chord.notes().end()));
        CHECK (findChord (chord.id) == &chord);
    }
}
