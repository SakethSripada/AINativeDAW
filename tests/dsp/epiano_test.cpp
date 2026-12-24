#include "StruckTests.h"
#include "dsp/devices/epiano/EpianoDevice.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

namespace
{
std::unique_ptr<Processor> make()       { return std::make_unique<EpianoDevice>(); }

/** The left side of a note that is held for the whole time. */
std::vector<float> note (std::initializer_list<Setting> settings, float pitch, float velocity, double seconds = 1.5, double rate = 48000)
{
    auto device = modeled (make, settings, rate);
    return play (*device, (std::size_t) (seconds * rate), std::array { on (0, 1, pitch, velocity) }).left;
}

/** The level of the nth partial beside the first, a tenth of a second into the note. */
double partial (const std::vector<float>& audio, float pitch, int n)
{
    const std::vector<float> part (audio.begin() + 4800, audio.begin() + 4800 + 32768);
    const Spectrum spectrum (part, 48000);
    return spectrum.levelDb (n * pitchToHz (pitch)) - spectrum.levelDb (pitchToHz (pitch));
}
}

TEST_CASE ("the electric piano passes the common checks", "[dsp][epiano]")      { checkCommon (make); }

TEST_CASE ("no electric piano setting clicks when stepped", "[dsp][epiano]")
{
    constexpr std::string_view jumps[] { "transpose", "tune", "stretch" };
    checkNoClicks (make, jumps);
}

TEST_CASE ("electric piano keys are in tune", "[dsp][epiano]")
{
    for (float model : { 0.0f, 1.0f })
        for (float pitch : { 28.0f, 45.0f, 60.0f, 76.0f, 96.0f })
        {
            INFO ("model " << model << ", key " << pitch);
            const auto audio = note ({ { "model", model }, { "wear", 0 } }, pitch, 0.6f);
            CHECK (std::abs (centsBetween (partialHz (audio, pitchToHz (pitch), 60), pitchToHz (pitch))) < (pitch < 40 ? 6 : 2.5));
        }
}

TEST_CASE ("a hard touch barks and a soft one is close to a pure tone", "[dsp][epiano]")
{
    for (float model : { 0.0f, 1.0f })
    {
        INFO ("model " << model);
        const std::initializer_list<Setting> settings { { "model", model }, { "wear", 0 } };
        const auto soft = note (settings, 52, 0.2f), hard = note (settings, 52, 1.0f);
        CHECK (levelBetween (hard, 0.05, 0.5) - levelBetween (soft, 0.05, 0.5) > 6);
        for (int n = 2; n <= 6; ++n) CHECK (partial (hard, 52, n) > partial (soft, 52, n) + 4);
        CHECK (partial (soft, 52, 4) < -30);
    }
}

TEST_CASE ("the pickup in the middle hears the octave, and a close one growls", "[dsp][epiano]")
{
    // Right before the pole the field changes the same to both sides, twice in every swing.
    CHECK (partial (note ({ { "wear", 0 }, { "pickupPosition", 0 } }, 52, 0.6f), 52, 2) > 12);
    CHECK (partial (note ({ { "wear", 0 }, { "pickupPosition", 60 } }, 52, 0.6f), 52, 2) < -5);

    const auto near = note ({ { "wear", 0 }, { "pickupDistance", 10 } }, 52, 0.8f), far = note ({ { "wear", 0 }, { "pickupDistance", 90 } }, 52, 0.8f);
    for (int n = 2; n <= 6; ++n) CHECK (partial (near, 52, n) > partial (far, 52, n) + 5);
}

TEST_CASE ("the attack of a tine has the high mode of a bar in it", "[dsp][epiano]")
{
    const auto levelOf = [] (float bell, double from)
    {
        const auto audio = note ({ { "wear", 0 }, { "bell", bell }, { "keyNoise", 0 } }, 60, 0.7f, 2);
        const std::vector<float> part (audio.begin() + (std::ptrdiff_t) (from * 48000), audio.begin() + (std::ptrdiff_t) (from * 48000) + 16384);
        return Spectrum (part, 48000).levelDb (7.11 * pitchToHz (60));
    };
    CHECK (levelOf (80, 0) > levelOf (0, 0) + 20);
    CHECK (levelOf (80, 0) > levelOf (80, 1) + 25);
}

TEST_CASE ("low notes ring longer, and the felt stops a note when its key is let go", "[dsp][epiano]")
{
    const auto fallIn = [] (float pitch) { const auto a = note ({ { "wear", 0 } }, pitch, 0.6f, 3); return levelBetween (a, 0.5, 0.7) - levelBetween (a, 2.5, 2.7); };
    CHECK (fallIn (36) < 9);
    CHECK (fallIn (60) > fallIn (36) + 3);
    CHECK (fallIn (84) > fallIn (60) + 8);

    for (float damper : { 100.0f, 800.0f })
    {
        auto device = modeled (make, { { "wear", 0 }, { "damper", damper }, { "damperNoise", 0 } });
        const auto audio = play (*device, 192000, std::array { on (0, 1, 60), off (24000, 1) }).left;
        const double before = levelBetween (audio, 0.4, 0.5);
        CHECK (levelBetween (audio, 0.5 + 0.0011 * damper, 0.55 + 0.0011 * damper) < before - 50);
        CHECK (levelBetween (audio, 0.5 + 0.0003 * damper, 0.52 + 0.0003 * damper) > before - 35);
        CHECK (levelBetween (audio, 0.6 + device->tailSeconds(), 4) < -80);
        CHECK (rms (audio, 191000, 192000) == 0.0);
    }
}

TEST_CASE ("electric piano notes that are struck again, stolen or stopped don't click", "[dsp][epiano]")
{
    // Felt and key make noise of their own, which isn't meant here.
    const std::initializer_list<Setting> quiet { { "wear", 0 }, { "damperNoise", 0 }, { "keyNoise", 0 }, { "bell", 0 }, { "voices", 1 }, { "hardness", 0 } };
    auto device = modeled (make, quiet);
    const auto stolen = play (*device, 48000, std::array { on (0, 1, 48), on (24000, 2, 55, 0.05f) }).left;
    CHECK (clickAt (stolen, 24000) < 2.5);

    device = modeled (make, quiet);
    const auto again = play (*device, 48000, std::array { on (0, 1, 48), on (24000, 2, 48, 0.3f) }).left;
    CHECK (clickAt (again, 24000) < 2.5);

    device = modeled (make, quiet);
    const auto stopped = play (*device, 48000, std::array { on (0, 1, 48), off (24000, 1) }).left;
    CHECK (clickAt (stopped, 24000) < 2.5);
}

TEST_CASE ("the electric piano's overtones don't fold back", "[dsp][epiano]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (float drive : { 0.0f, 18.0f })
        {
            INFO ("drive " << drive << " at " << rate);
            const auto audio = note ({ { "wear", 0 }, { "bell", 0 }, { "keyNoise", 0 }, { "pickupDistance", 0 }, { "drive", drive }, { "decay", 400 } }, 84, 1.0f, 2, rate);
            const std::vector<float> part (audio.begin() + 24000, audio.begin() + 24000 + 32768);
            const Spectrum spectrum (part, rate);
            CHECK (spectrum.worstSpurDb (pitchToHz (84), 60, 18000) - spectrum.levelDb (pitchToHz (84)) < -65);
        }
}

TEST_CASE ("tremolo swells or moves from side to side", "[dsp][epiano]")
{
    const auto swing = [] (float kind, bool isOfBoth)
    {
        auto device = modeled (make, { { "tremolo", kind }, { "tremoloRate", 2 }, { "tremoloDepth", 80 } });
        const auto audio = play (*device, 96000, std::array { on (0, 1, 48) });
        double least = 100, most = -100;
        for (double t = 0.5; t < 1.4; t += 0.05)
        {
            const double left = levelBetween (audio.left, t, t + 0.05), right = levelBetween (audio.right, t, t + 0.05);
            const double now = isOfBoth ? decibels (std::pow (10, left / 20) + std::pow (10, right / 20)) : left - right;
            least = std::min (least, now);
            most = std::max (most, now);
        }
        return most - least;
    };
    CHECK (swing (1, true) > 9);
    CHECK (swing (1, false) < 0.1);
    CHECK (swing (2, false) > 18);
}

TEST_CASE ("drive that opens from nothing doesn't click", "[dsp][epiano]")
{
    for (float model : { 0.0f, 1.0f })
    {
        auto device = modeled (make, { { "model", model }, { "wear", 0 }, { "keyNoise", 0 }, { "bell", 0 }, { "drive", 0 } });
        CHECK (clickAt (withStep (*device, "drive", 0.5f), 24064) < 2);
    }
}

TEST_CASE ("a key that is struck again after the model changed plays the new one", "[dsp][epiano]")
{
    const auto struck = [] (bool hadTine)
    {
        auto device = modeled (make, { { "model", hadTine ? 0.0f : 1.0f }, { "wear", 0 }, { "damper", 3000 }, { "damperNoise", 0 } });
        play (*device, 24000, std::array { on (0, 1, 48, 0.3f), off (12000, 1) });
        set (*device, "model", 1);
        play (*device, 512, {});
        return play (*device, 48000, std::array { on (0, 2, 48) }).left;
    };
    const auto before = struck (true), always = struck (false);
    for (int n = 2; n <= 4; ++n) CHECK (std::abs (partial (before, 48, n) - partial (always, 48, n)) < 2);
}

TEST_CASE ("the felt is as quick at every sample rate", "[dsp][epiano]")
{
    const auto fall = [] (double rate)
    {
        auto device = modeled (make, { { "damperNoise", 0 } }, rate);
        const auto audio = play (*device, (std::size_t) rate, std::array { on (0, 1, 48), off ((int) (0.5 * rate), 1) }).left;
        return levelBetween (audio, 0.5, 0.52, rate) - levelBetween (audio, 0.46, 0.48, rate);
    };
    const double usual = fall (48000);
    for (double rate : { 44100.0, 96000.0, 192000.0 }) CHECK (std::abs (fall (rate) - usual) < 0.7);
}

TEST_CASE ("new notes of the electric piano feel the pressure that is there", "[dsp][epiano]")
{
    auto device = modeled (make, { { "wear", 0 }, { "bell", 0 }, { "keyNoise", 0 } });
    CHECK (swingFromPressure (*device) > 40);
    device->reset();
    CHECK (swingFromPressure (*device, 0) < 10);
}
