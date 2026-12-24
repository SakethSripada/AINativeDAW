#include "notation/Notes.h"
#include "notation/Pitch.h"
#include <catch2/catch_test_macros.hpp>
#include <random>
#include <set>

using namespace daw::notation;

namespace
{
constexpr Ticks beat = ticksPerBeat;
const std::vector<Lane> drums { { "Kick", 0, 36 }, { "Snare", 1, 38 }, { "Open Hat", 2, 46 } };

std::vector<Note> parseOne (std::string_view text)
{
    const auto parsed = parseNotes (text, {});
    if (! parsed) FAIL (parsed.error().message);
    return parsed->at (0);
}

std::string errorFrom (std::string_view text)
{
    NotesContext context;
    context.lanes = drums;
    const auto parsed = parseNotes (text, context);
    REQUIRE (! parsed);
    return parsed.error().message;
}
}

TEST_CASE ("times read and print exactly", "[notation]")
{
    CHECK (parseTicks ("2.5") == beat * 5 / 2);
    CHECK (parseTicks (".25") == beat / 4);
    CHECK (parseTicks ("1/3") == beat / 3);
    CHECK (parseTicks ("2+1/3") == 2 * beat + beat / 3);
    CHECK (parseTicks ("3-20t") == 3 * beat - 20);
    for (auto bad : { "", ".", "x", "1..2", "1/0", "2+", "2.5.1", "99999999999" }) CHECK (! parseTicks (bad));

    for (Ticks t = 0; t < 2 * beat; ++t)
        REQUIRE (parseTicks (printTicks (t)) == t);

    CHECK (printPosition (*parsePosition ("5.3.5")) == "5.3.5");
    CHECK (parsePosition ("5")->beat == beat);
    CHECK (! parsePosition ("0"));
    CHECK (! parsePosition ("5.0"));
}

TEST_CASE ("chords spell the right notes", "[notation]")
{
    CHECK (*parseChord ("F#m9") == std::vector { 54, 57, 61, 64, 68 });
    CHECK (*parseChord ("C/E,o4") == std::vector { 52, 60, 64, 67 });
    CHECK (*parseChord ("Bbmaj7") == std::vector { 58, 62, 65, 69 });
    CHECK (! parseChord ("Hm"));
    CHECK (! parseChord ("Cmaj13#11"));
}

TEST_CASE ("events expand into notes", "[notation]")
{
    const auto bass = parseOne ("F#1@1:2.5 >A1@2.5:.5 | D1@4:1v90");
    REQUIRE (bass.size() == 3);
    CHECK (bass[0] == Note { 0, 30, beat * 5 / 2 });
    CHECK (bass[1].slide);
    CHECK (bass[2] == Note { 7 * beat, 26, beat, 90 });

    const auto roll = parseOne ("C4@3:.5v60-110*6");
    REQUIRE (roll.size() == 6);
    CHECK (roll.front().velocity == 60);
    CHECK (roll.back().velocity == 110);
    CHECK (roll.back().start + roll.back().length == 2 * beat + beat / 2);

    CHECK (parseOne ("C4: 1..4.5/.5 | %*3").size() == 32);
    CHECK (parseOne ("C4: 1..2+2/3/1/3").size() == 6);
    CHECK (parseOne ("{Am7}@1:4").size() == 4);
    CHECK (parseOne ("b3 C4@1").front().start == 8 * beat);
}

TEST_CASE ("lanes go to their channels", "[notation]")
{
    NotesContext context;
    context.lanes = drums;
    const auto parsed = parseNotes ("kick: 1 2.75; Snare: 2 4\n\"Open Hat\"(v80 .5): 2.5; b2 C2@1", context);
    REQUIRE (parsed);
    CHECK (parsed->at (0).size() == 3);
    CHECK (parsed->at (1).size() == 2);
    CHECK (parsed->at (2).front() == Note { beat * 3 / 2, 46, beat / 2, 80 });
    CHECK (parseNotes ("Kick: -", context)->at (0).empty());
    CHECK (*parseNotes ("Kick: 1 3\\nSnare: 2 4", context) == *parseNotes ("Kick: 1 3\nSnare: 2 4", context));
}

TEST_CASE ("a pitch after the beat is corrected", "[notation]")
{
    CHECK (parseNotes ("1:1.5@F1", {}).error().message.find ("write F1@1:1.5") != std::string::npos);
}

TEST_CASE ("errors say where and how to fix it", "[notation]")
{
    CHECK (errorFrom ("kik: 1").find ("lanes here: Kick, Snare, \"Open Hat\"") != std::string::npos);
    CHECK (errorFrom ("Kick: 1 | 5.5").find ("bar 2 '5.5'") != std::string::npos);
    CHECK (errorFrom ("1 2 3").find ("no pitch") != std::string::npos);
    CHECK (errorFrom ("Kick: 1v200").find ("1..127") != std::string::npos);
    CHECK (errorFrom ("Kick: 1..4").find ("step") != std::string::npos);
    CHECK (errorFrom ("H4@1").find ("not a pitch") != std::string::npos);
    CHECK (errorFrom ("Kick: 1..4.99/.001 | %*999").find ("more than 100000 notes") != std::string::npos);
    CHECK (errorFrom ("Kick: 1..4.99/.001*64 1..4.99/.001*64").find ("more than 100000 notes") != std::string::npos);
    CHECK (errorFrom ("Kick: %").find ("no previous bar") != std::string::npos);
}

TEST_CASE ("any notes survive printing and parsing", "[notation]")
{
    std::mt19937 random (7);
    const auto pick = [&] (auto... values) { const int all[] { values... }; return all[random() % sizeof... (values)]; };

    for (int round = 0; round < 5000; ++round)
    {
        NotesContext context;
        context.lanes = drums;
        ChannelNotes notes;
        const bool melodic = round % 2 == 0;

        for (int channel = 0; channel < 3; ++channel)
        {
            std::set<Note> unique;

            for (int i = pick (0, 1, 5, 12); --i >= 0;)
            {
                Note n;
                const int grid = pick ((int) beat / 4, (int) beat / 3, (int) beat, 1);
                n.start = (Ticks) (random() % (16 * beat / grid)) * grid;
                n.length = pick ((int) beat / 4, (int) beat / 4, (int) beat, 1 + (int) (random() % 9000));
                n.pitch = melodic ? 24 + (int) (random() % 72) : drums[(std::size_t) channel].pitch;
                n.velocity = pick (100, 100, 1 + (int) (random() % 127));
                n.slide = pick (0, 0, 0, 1) != 0;
                n.chance = pick (100, 100, 50);
                n.mute = pick (0, 0, 0, 1) != 0;
                n.pan = pick (0, 0, -30);
                n.fine = pick (0, 0, 15);
                n.release = pick (64, 64, 20);
                unique.insert (n);

                if (random() % 3 == 0)
                {
                    const int count = 3 + (int) (random() % 7), end = 1 + (int) (random() % 127);
                    const Ticks from = n.start;

                    for (int k = 0; k < count; ++k)
                    {
                        auto hit = n;
                        hit.start = from + scaled (beat, k, count);
                        hit.length = from + scaled (beat, k + 1, count) - hit.start;
                        hit.velocity = (int) scaled (n.velocity * (count - 1 - k) + end * k, 1, count - 1);
                        unique.insert (hit);
                    }
                }
            }

            if (! unique.empty())
                notes[channel] = { unique.begin(), unique.end() };
        }

        const auto text = printNotes (notes, context);
        const auto parsed = parseNotes (text, context);
        INFO (text);
        if (! parsed) FAIL (parsed.error().message);
        REQUIRE (*parsed == notes);
        REQUIRE (printNotes (*parsed, context) == text);
    }
}

TEST_CASE ("random text never crashes the parser", "[notation]")
{
    std::mt19937 random (3);
    const std::string_view characters = "0123456789.:/|%*@>[]{}()v-+tb#CFmp!; \n\"";

    for (int round = 0; round < 50000; ++round)
    {
        std::string text (random() % 24, ' ');
        for (auto& c : text) c = characters[random() % characters.size()];
        (void) parseNotes (text, {});
    }
}

TEST_CASE ("what the notes of a melody share is written once", "[notation]")
{
    NotesContext context;
    const std::vector<Lane> keys { { "Keys", 0, 60 } };
    context.lanes = keys;
    const auto parsed = parseNotes ("Keys(v127 .5): C2@1 D2@1.5 E2@2 F2@2.5:1 G2@4v90", context);
    REQUIRE (parsed);
    const auto text = printNotes (*parsed, context);
    CHECK (text == "Keys(.5 v127): C2@1 D2@1.5 E2@2 F2@2.5:1 G2@4v90");
    CHECK (*parseNotes (text, context) == *parsed);

    // One or two notes are shorter without.
    const auto few = parseNotes ("C2@1v90 D2@2", context);
    REQUIRE (few);
    CHECK (printNotes (*few, context) == "C2@1v90 D2@2");
}
