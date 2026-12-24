#include "notation/Groove.h"
#include "notation/NoteTools.h"
#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw::notation;
using Catch::Approx;
using List = std::vector<Note>;

namespace
{
constexpr Ticks beat = ticksPerBeat, sixteenth = beat / 4, bar = 4 * beat;

Note note (Ticks start, int pitch = 60, Ticks length = sixteenth, int velocity = 100)
{
    Note n;
    n.start = start;
    n.pitch = pitch;
    n.length = length;
    n.velocity = velocity;
    return n;
}

std::vector<Ticks> startsOf (const List& notes)
{
    std::vector<Ticks> starts;
    for (auto& n : notes) starts.push_back (n.start);
    return starts;
}
}

TEST_CASE ("swing delays every second step", "[notation][groove]")
{
    const auto half = swing (0.5, sixteenth);
    CHECK (half.played (0) == 0);
    CHECK (half.played (sixteenth) == Approx (1.25 * sixteenth));
    CHECK (half.played (2 * sixteenth) == 2 * sixteenth);
    CHECK (half.played (beat + 3 * sixteenth) == Approx (beat + 3.25 * sixteenth));

    // Triplets.
    CHECK (swing (2.0 / 3.0, beat / 2).played (beat / 2) == Approx (2.0 / 3.0 * beat));

    // A roll keeps its order, and what is between steps moves less than the step itself.
    double last = -1;
    for (Ticks at = 0; at < bar; at += 7)
    {
        const double now = swing (1, sixteenth).played (at);
        CHECK (now > last);
        CHECK (now >= (double) at);
        last = now;
    }

    CHECK (half.scaled (0).isStraight());
    CHECK (half.scaled (2).played (sixteenth) == Approx (1.5 * sixteenth));
    CHECK (Groove().played (1234) == 1234);
}

TEST_CASE ("a groove starts again with the bar", "[notation][groove]")
{
    // Seven eighths: the first of the second bar isn't the late one.
    const auto eighths = swing (1, beat / 2).inBars (7 * beat / 2);
    CHECK (eighths.played (beat / 2) == 0.75 * beat);
    CHECK (eighths.played (7 * beat / 2) == 3.5 * beat);
    CHECK (eighths.played (4 * beat) == 4.25 * beat);
    for (Ticks at : { 0 * beat, beat / 2, 3 * beat, 7 * beat / 2, 5 * beat }) CHECK (eighths.written (eighths.played (at)) == at);

    Groove two;
    two.steps.resize (32);
    two.steps[0].late = 0.1;
    two.steps[16].loudness = 50;
    CHECK (two.inBars (bar).played (bar) == bar);                               // two bars stay two bars
    CHECK (two.inBars (bar).velocity (bar, 100) == 50);
    CHECK (two.inBars (3 * beat).played (6 * beat) > 6.0 * beat);               // two bars of a waltz are shorter
    CHECK (two.inBars (sixteenth / 2).restart == 0);                            // steps that don't fit just go on
}

TEST_CASE ("a groove is taken from notes and written as text", "[notation][groove]")
{
    // Two bars: the second sixteenth is late by 10 and 14 % and soft, the fourth beat early.
    List notes;
    for (int b = 0; b < 2; ++b)
    {
        notes.push_back (note (b * bar, 60, 100, 100));
        notes.push_back (note (b * bar + sixteenth + (b == 0 ? 96 : 134), 60, 100, 50));
        notes.push_back (note (b * bar + 3 * beat - 48, 60, 100, 100));
    }

    const auto groove = takeGroove (notes, bar);
    REQUIRE (groove.steps.size() == 16);
    CHECK (groove.steps[1].late == Approx (0.12));
    CHECK (groove.steps[12].late == Approx (-0.05));
    CHECK (groove.steps[2] == Groove::Step());
    CHECK (groove.steps[1].loudness == 60);
    CHECK (groove.steps[0].loudness == 120);

    const auto text = printGroove (groove);
    const auto again = parseGroove (text);
    REQUIRE (again);
    CHECK (printGroove (*again) == text);
    CHECK (again->played (sixteenth) == Approx (sixteenth * 1.12));
    CHECK (again->velocity (sixteenth, 100) == 60);
    CHECK (again->velocity (sixteenth, 1) == 1);

    CHECK (parseGroove ("0 12/80")->steps.size() == 2);
    CHECK (parseGroove ("")->steps.empty());
    for (const char* wrong : { "0 60", "x", "0/0", "0/", "1.5" }) CHECK_FALSE (parseGroove (wrong));
}

TEST_CASE ("quantize moves notes part of the way", "[notation][tools]")
{
    const List original { note (100), note (sixteenth - 200), note (beat + 60, 64), note (bar - 40, 67) };

    auto half = original;
    tools::quantize (half, { .strength = 0.5 }, bar);
    CHECK (startsOf (half) == std::vector<Ticks> { 50, sixteenth - 100, beat + 30, bar - 20 });

    auto full = original;
    tools::quantize (full, {}, bar);
    CHECK (startsOf (full) == std::vector<Ticks> { 0, sixteenth, beat, bar - sixteenth });
    CHECK (full[0].length == sixteenth);

    auto none = original;
    tools::quantize (none, { .strength = 0 }, bar);
    CHECK (none == original);

    auto swung = original;
    tools::quantize (swung, { .swing = 0.5 }, bar);
    CHECK (swung[1].start == sixteenth + sixteenth / 4);

    List ends { note (100, 60, 900) };
    tools::quantize (ends, { .movesEnds = true }, bar);
    CHECK (ends[0].start == 0);
    CHECK (ends[0].length == sixteenth);
}

TEST_CASE ("strum, flam, chop and legato", "[notation][tools]")
{
    List chord { note (beat, 67, beat), note (beat, 60, beat), note (beat, 64, beat), note (3 * beat, 50) };
    auto up = chord;
    tools::strum (up, 200, tools::Stroke::up, 0.5);
    CHECK (up[0] == note (beat, 60, beat, 50));
    CHECK (up[1] == note (beat + 100, 64, beat - 100, 75));
    CHECK (up[2] == note (beat + 200, 67, beat - 200, 100));
    CHECK (up[3] == note (3 * beat, 50));

    auto down = chord;
    tools::strum (down, 200, tools::Stroke::down, -0.5);
    CHECK (down[0] == note (beat, 67, beat));
    CHECK (down[2] == note (beat + 200, 60, beat - 200, 50));

    List two { note (0, 60, beat), note (0, 64, beat), note (beat, 60, beat), note (beat, 64, beat) };
    tools::strum (two, 10, tools::Stroke::alternate, 0);
    CHECK (two[1].pitch == 64);
    CHECK (two[3].pitch == 60);

    List hits { note (0), note (beat) };
    tools::flam (hits, 240, 2, 0.5);
    CHECK (startsOf (hits) == std::vector<Ticks> { 0, beat - 480, beat - 240, beat });
    CHECK (hits[1].velocity == 50);

    List longNote { note (100, 60, 1000) };
    tools::chop (longNote, 400);
    CHECK (longNote == List { note (100, 60, 400), note (500, 60, 400), note (900, 60, 200) });

    List line { note (0), note (beat, 62), note (beat, 65), note (2 * beat, 64, 5 * beat) };
    tools::legato (line, 60, bar);
    CHECK (line[0].length == beat - 60);
    CHECK (line[1].length == beat - 60);
    CHECK (line[2].length == beat - 60);
    CHECK (line[3].length == 2 * beat);
}

TEST_CASE ("chords and humanize", "[notation][tools]")
{
    List notes { note (0, 60), note (0, 64), note (beat, 125) };
    tools::addChords (notes, [] (int) { return std::vector { 0, 4, 7 }; });
    std::vector<int> pitches;
    for (auto& n : notes) pitches.push_back (n.pitch);
    CHECK (pitches == std::vector { 60, 64, 67, 68, 71, 125 });

    List straight;
    for (int i = 0; i < 64; ++i) straight.push_back (note (i * sixteenth));
    auto loose = straight, same = straight, other = straight;
    const tools::Humanize how { .time = 100, .velocity = 10, .length = 0.2 };
    tools::humanize (loose, how, 4 * bar);
    tools::humanize (same, how, 4 * bar);
    tools::humanize (other, { .time = 100, .velocity = 10, .length = 0.2, .seed = 2 }, 4 * bar);
    CHECK (loose == same);
    CHECK (loose != other);
    CHECK (std::is_sorted (loose.begin(), loose.end()));

    int early = 0, late = 0;
    for (std::size_t i = 0; i < loose.size(); ++i)
    {
        const auto by = loose[i].start - straight[i].start;
        CHECK (std::abs (by) <= 100);
        CHECK (std::abs (loose[i].velocity - 100) <= 10);
        CHECK (std::abs (loose[i].length - sixteenth) <= sixteenth / 5);
        early += by < 0;
        late += by > 0;
    }
    CHECK (early > 15);
    CHECK (late > 15);
}
