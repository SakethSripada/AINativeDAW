#include "modulation/Shapes.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <cmath>
#include <numbers>

using namespace daw;
using namespace daw::modulation;
using Catch::Approx;

namespace
{
CycleShape custom (const char* text)
{
    auto shape = parseCycle (text);
    REQUIRE (shape);
    return *shape;
}
}

TEST_CASE ("LFO shapes go where they should", "[modulation]")
{
    const auto at = [] (LfoShape shape, double cycles) { return cycleValue (shape, nullptr, 1, cycles, 0.0); };

    CHECK (at (LfoShape::sine, 5.25) == Approx (1.0));
    CHECK (at (LfoShape::triangle, 0.125) == Approx (0.5));
    CHECK (at (LfoShape::triangle, -0.25) == Approx (-1.0));
    CHECK (at (LfoShape::sawUp, 2.75) == Approx (0.5));
    CHECK (at (LfoShape::sawDown, 0.75) == Approx (-0.5));
    CHECK (at (LfoShape::square, 0.25) == Approx (1.0));
    CHECK (at (LfoShape::square, 0.75) == Approx (-1.0));

    CHECK (at (LfoShape::random, 3.1) == at (LfoShape::random, 3.9));
    CHECK (at (LfoShape::random, 3.1) != at (LfoShape::random, 4.1));
    CHECK (at (LfoShape::smoothRandom, 3.999999) == Approx (at (LfoShape::random, 4.0)).margin (0.0001));
}

TEST_CASE ("smoothing averages over time without a delay", "[modulation]")
{
    const auto shape = GENERATE (LfoShape::sine, LfoShape::triangle, LfoShape::sawUp, LfoShape::square, LfoShape::random, LfoShape::smoothRandom, LfoShape::custom);
    const auto curve = custom ("0.1=0 0.25=1~.5 0.5=0.3_ 0.75=0~-.8");
    const double width = GENERATE (0.05, 0.4, 1.7);

    for (double cycles : { 0.02, 0.5, 0.76, 1000.97 })
    {
        // The average of many values is what the formula has to give at once.
        constexpr int number = 200000;
        double sum = 0;
        for (int i = 0; i < number; ++i) sum += cycleValue (shape, &curve, 7, cycles + width * ((i + 0.5) / number - 0.5), 0.0);
        CHECK (cycleValue (shape, &curve, 7, cycles, width) == Approx (sum / number).margin (0.0002));
    }
}

TEST_CASE ("a curve is read like automation", "[modulation]")
{
    const auto shape = custom ("0=0 0.25=1~.5 0.5=0.3_ 0.75=-1");
    CHECK (shape.value (0.125) == Approx (0.5));
    CHECK (shape.value (0.3125) > 0.85);                 // starts slowly
    CHECK (shape.value (0.7) == Approx (0.3));
    CHECK (shape.value (0.875) == Approx (-0.5));       // on the way back to the start

    CHECK (! parseCycle (""));
    CHECK (! parseCycle ("0.5"));
    CHECK (! parseCycle ("0=0 1.5=1"));
    CHECK (! parseCycle ("0=2"));
    CHECK (! parseCycle ("0.5=0 0.2=1"));
    CHECK (parseSteps ("100 0, 50 -20")->size() == 4);
    CHECK (! parseSteps ("100 abc"));
    CHECK (parseSteps ("+5 -.5 7.")->size() == 3);
    for (auto* wrong : { "-", "--5", "1-2", "1.2.3", ".", "5+" }) CHECK (! parseSteps (wrong));
    CHECK (! parseCycle ("0=0 0.5=1-0"));
}

TEST_CASE ("swing keeps every second cycle in place", "[modulation]")
{
    CHECK (withSwing (4.0, 0.3) == Approx (4.0));
    CHECK (withSwing (5.3, 0.3) == Approx (5.0));
    CHECK (withSwing (-1.0, 0.0) == Approx (-1.0));
    CHECK (withSwing (5.65, 0.3) == Approx (5.5));
}

TEST_CASE ("steps glide from the one before", "[modulation]")
{
    const float steps[] { 1.0f, 0.0f, -0.5f };
    CHECK (stepValue (steps, 0.5, 0.0) == Approx (1.0));
    CHECK (stepValue (steps, 4.9, 0.0) == Approx (0.0));
    CHECK (stepValue (steps, 1.25, 0.5) == Approx (0.5));
    CHECK (stepValue (steps, 3.0, 0.5) == Approx (-0.5));
}

TEST_CASE ("random values keep to their settings", "[modulation]")
{
    std::set<double> values;
    int changes = 0;

    for (int i = 0; i < 2000; ++i)
    {
        const double value = randomValue ({ .seed = 3, .levels = 4 }, i + 0.5);
        CHECK (std::abs (value) <= 1.0);
        values.insert (value);
        changes += randomValue ({ .seed = 3, .chance = 0.25 }, i + 0.5) != randomValue ({ .seed = 3, .chance = 0.25 }, i + 1.5);
    }

    CHECK (values.size() == 4);
    CHECK (changes / 2000.0 == Approx (0.25).margin (0.04));
    CHECK (randomValue ({ .glide = 1.0 }, 5.0) == Approx (randomValue ({}, 4.5)));
}

TEST_CASE ("an envelope goes through its stages", "[modulation]")
{
    const EnvelopeSettings s { .attack = 0.1, .hold = 0.1, .decay = 0.2, .release = 0.2, .sustain = 0.4 };
    const std::vector<SongNote> one { { 1.0, 2.0 } };
    CHECK (envelopeValue (s, one, 0.99) == 0.0);
    CHECK (envelopeValue (s, one, 1.05) == Approx (0.5));
    CHECK (envelopeValue (s, one, 1.15) == Approx (1.0));
    CHECK (envelopeValue (s, one, 1.45) == Approx (0.4));
    CHECK (envelopeValue (s, one, 2.0) == Approx (0.4));
    CHECK (envelopeValue (s, one, 2.05) < 0.2);
    CHECK (envelopeValue (s, one, 2.21) == 0.0);

    // A second note goes on from where the first one is, so nothing jumps.
    const std::vector<SongNote> two { { 1.0, 1.5 }, { 1.52, 2.0 } };
    double before = envelopeValue (s, two, 0.0);

    for (double t = 0; t < 3.0; t += 0.0005)
    {
        const double value = envelopeValue (s, two, t);
        CHECK (std::abs (value - before) < 0.02);
        before = value;
    }

    // A delay moves the whole envelope.
    auto late = s;
    late.delay = 0.7;
    for (double t : { 1.05, 1.3, 1.9, 2.1 }) CHECK (envelopeValue (late, one, t + 0.7) == Approx (envelopeValue (s, one, t)));
}

TEST_CASE ("an envelope doesn't lose its way among many notes", "[modulation]")
{
    // Sixteenths at 120 BPM, under a delay that is longer than eight of them.
    std::vector<SongNote> quick;
    for (int i = 0; i < 64; ++i) quick.push_back ({ i * 0.125, i * 0.125 + 0.12 });
    const EnvelopeSettings s { .attack = 0.05, .decay = 0.5, .release = 0.4, .sustain = 0.7 };
    auto late = s;
    late.delay = 1.6;
    for (double t = 0.3; t < 9; t += 0.013) CHECK (envelopeValue (late, quick, t + 1.6) == Approx (envelopeValue (s, quick, t)));

    // An attack that takes longer than all of them together goes on rising.
    const EnvelopeSettings slow { .attack = 4, .release = 1, .sustain = 1 };
    double before = envelopeValue (slow, quick, 0.119);
    for (int i = 1; i < 64; ++i)
    {
        const double value = envelopeValue (slow, quick, i * 0.125 + 0.119);
        CHECK (value > before * 0.999);
        before = value;
    }

    // A chord is one event, however many notes it has.
    std::vector<SongNote> chords;
    for (double start : { 0.0, 2.0 }) for (int i = 0; i < 12; ++i) chords.push_back ({ start, start + 2 });
    const std::vector<SongNote> single { { 0, 2 }, { 2, 4 } };
    const EnvelopeSettings held { .attack = 0.1, .decay = 0.2, .release = 0.3, .sustain = 0.8 };
    for (double t = 0; t < 5; t += 0.007) CHECK (envelopeValue (held, chords, t) == Approx (envelopeValue (held, single, t)));
}

TEST_CASE ("an envelope is let go when the last note is", "[modulation]")
{
    const EnvelopeSettings s { .attack = 0.01, .decay = 0.1, .release = 0.2, .sustain = 0.6 };
    const auto notes = heldTogether ({ { 0, 4 }, { 0.5, 0.6 }, { 3.9, 5 }, { 7, 8 } });
    for (double t : { 0.45, 1.0, 2.0, 3.85, 4.5 }) CHECK (envelopeValue (s, notes, t) == Approx (0.6).margin (0.001));
    CHECK (envelopeValue (s, notes, 5.1) < 0.2);
    CHECK (envelopeValue (s, notes, 6.9) == 0.0);
    CHECK (envelopeValue (s, notes, 8.3) == 0.0);
}

TEST_CASE ("notes give their pitch, velocity or number", "[modulation]")
{
    const std::vector<SongNote> notes { { 0, 1, 36, 127 }, { 1, 2, 60, 0 }, { 2, 3, 84, 64 } };
    CHECK (notesValue ({}, notes, 1.5) == Approx (0.5));
    CHECK (notesValue ({}, notes, 9.0) == Approx (1.0));
    CHECK (notesValue ({ .glide = 0.5 }, notes, 1.25) == Approx (0.25));
    CHECK (notesValue ({ .follow = NotesFollow::velocity }, notes, 0.5) == Approx (1.0));
    CHECK (notesValue ({ .follow = NotesFollow::count, .count = 3 }, notes, 1.5) == Approx (0.5));
}
