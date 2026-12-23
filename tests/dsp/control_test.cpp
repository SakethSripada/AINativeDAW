#include "dsp/control/Envelope.h"
#include "dsp/control/Glide.h"
#include "dsp/control/Lfo.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <vector>

using namespace daw::dsp;
using Catch::Approx;

namespace
{
EnvelopeSettings pluckSettings()
{
    EnvelopeSettings s;
    s.delay = 10;
    s.attack = 20;
    s.hold = 30;
    s.decay = 100;
    s.sustain = 0.25;
    s.release = 50;
    s.attackBend = 1.5;
    return s;
}
}

TEST_CASE ("envelope stages last exactly as long as they should", "[dsp][control]")
{
    const auto settings = pluckSettings();
    Envelope envelope;
    envelope.start (settings);
    std::vector<float> y (400);
    envelope.render (y.data(), 200, settings);
    envelope.release (settings);
    envelope.render (y.data() + 200, 200, settings);

    CHECK (y[10] == 0.0f);
    CHECK (y[11] > 0.0f);
    CHECK (y[29] < 1.0f);
    CHECK (y[30] == 1.0f);
    CHECK (y[60] == 1.0f);
    CHECK (y[61] < 1.0f);
    CHECK (y[160] == Approx (0.25f));
    CHECK (y[200] == Approx (0.25f));
    CHECK (y[249] > 0.0f);
    CHECK (y[250] == 0.0f);
    CHECK (! envelope.isActive());
}

TEST_CASE ("an envelope gives the same levels however it is advanced", "[dsp][control]")
{
    const auto settings = pluckSettings();
    Envelope whole, pieces, leaps;
    std::vector<float> a (256), b (256);

    for (auto* e : { &whole, &pieces, &leaps })
        e->start (settings);

    whole.render (a.data(), 256, settings);

    for (int i = 0; i < 256; i += 7)
    {
        CHECK (leaps.level() == Approx (a[(std::size_t) i]).margin (1.0e-6));
        pieces.render (b.data() + i, std::min (7, 256 - i), settings);
        leaps.advance (7, settings);
    }

    for (std::size_t i = 0; i < 256; ++i)
        CHECK (a[i] == Approx (b[i]).margin (1.0e-6));
}

TEST_CASE ("a retriggered envelope carries on from its level", "[dsp][control]")
{
    auto settings = pluckSettings();
    settings.delay = 0;
    Envelope envelope;
    envelope.start (settings);
    envelope.advance (100, settings);
    const double level = envelope.level();
    REQUIRE (level > 0.25);
    envelope.start (settings);
    CHECK (envelope.level() == level);
    envelope.advance (20, settings);
    CHECK (envelope.level() == 1.0);

    // Shortening a release that is under way keeps the level and brings the end closer.
    envelope.release (settings);
    envelope.advance (25, settings);
    const double before = envelope.level();
    settings.release = 20;
    envelope.advance (1, settings);
    CHECK (envelope.level() < before);
    CHECK (envelope.level() > before * 0.6);
    envelope.advance (9, settings);
    CHECK (! envelope.isActive());
}

TEST_CASE ("a glide arrives on the exact sample", "[dsp][control]")
{
    for (double bend : { -8.0, 0.0, 5.0 })
    {
        Glide glide;
        glide.jump (48);
        glide.moveTo (60, 1000, bend);
        glide.advance (999);
        CHECK (glide.value() < 60.0);
        CHECK (glide.valueAfter (1) == 60.0);
        glide.advance (1);
        CHECK (glide.value() == 60.0);
        CHECK (glide.remaining() == 0);
    }

    Glide glide;
    glide.jump (48);
    glide.moveTo (60, 1000, 0);
    glide.advance (500);
    CHECK (glide.value() == Approx (54.0));
    glide.moveTo (48, 100, 0);
    CHECK (glide.value() == Approx (54.0));
}

TEST_CASE ("LFO shapes, modes, delay and rise", "[dsp][control]")
{
    LfoSettings settings;
    settings.cyclesPerSample = 0.001;
    const auto after = [&settings] (int samples)
    {
        Lfo lfo;
        lfo.start (1);
        lfo.advance (samples, settings);
        return lfo.value (settings);
    };

    CHECK (after (250) == Approx (1.0f));
    CHECK (after (1250) == Approx (1.0f));

    settings.startPhase = 0.25;
    CHECK (after (250) == Approx (0.0f).margin (1.0e-6));
    settings.startPhase = 0;

    settings.delay = 100;
    CHECK (after (99) == 0.0f);
    CHECK (after (350) == Approx (1.0f));
    settings.rise = 500;
    CHECK (after (350) == Approx (0.5f));
    settings.delay = settings.rise = 0;

    settings.shape = LfoShape::sawUp;
    settings.mode = LfoMode::oneShot;
    CHECK (after (5000) == Approx (1.0f));
    settings.mode = LfoMode::envelope;
    CHECK (after (500) == Approx (0.5f));
    settings.mode = LfoMode::trigger;

    settings.numSteps = 4;
    settings.steps = { 1.0f, -1.0f, 0.5f, 0.0f };
    settings.shape = LfoShape::steps;
    CHECK (after (300) == -1.0f);
    CHECK (after (600) == 0.5f);
    settings.shape = LfoShape::points;
    CHECK (after (125) == Approx (0.0f).margin (1.0e-5));

    settings.shape = LfoShape::sampleAndHold;
    CHECK (after (100) == after (900));
    CHECK (after (100) != after (1100));
}
