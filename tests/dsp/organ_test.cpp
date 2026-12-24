#include "StruckTests.h"
#include "dsp/devices/organ/OrganDevice.h"
#include "dsp/devices/organ/Tonewheels.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

namespace
{
std::unique_ptr<Processor> make()       { return std::make_unique<OrganDevice>(); }

/** Only the given drawbars, on a clean instrument. */
std::unique_ptr<Processor> withDrawbars (std::initializer_list<std::pair<int, float>> bars, std::initializer_list<Setting> more = {}, double rate = 48000)
{
    auto device = prepared (make, { rate, 512 });
    for (int i = 1; i <= 9; ++i) set (*device, "drawbar" + std::to_string (i), 0);
    for (auto& [bar, value] : bars) set (*device, "drawbar" + std::to_string (bar), value);
    for (auto* id : { "drive", "leakage", "velocity" }) set (*device, id, 0);
    for (auto& s : more) set (*device, s.id, s.value);
    device->reset();
    return device;
}

std::vector<float> hold (Processor& device, float key, std::size_t length = 72000)
{
    return play (device, length, std::array { on (0, 1, key) }).left;
}
}

TEST_CASE ("the organ passes the common checks", "[dsp][organ]")        { checkCommon (make); }

TEST_CASE ("no organ setting clicks when stepped", "[dsp][organ]")
{
    constexpr std::string_view jumps[] { "transpose", "tune", "foldback" };
    checkNoClicks (make, jumps);
}

TEST_CASE ("the wheels are as far from equal temperament as their gears make them", "[dsp][organ]")
{
    CHECK (std::abs (organ::hzOfWheel (organ::wheelOfKey (69)) - 440.0) < 1.0e-9);
    for (int w = 0; w < organ::numWheels; ++w)
        CHECK (std::abs (centsBetween (organ::hzOfWheel (w), pitchToHz (organ::keyOfWheel (w)))) < 2.0);

    auto device = withDrawbars ({ { 3, 8 } });
    CHECK (std::abs (centsBetween (partialHz (hold (*device, 60), 262, 50), organ::hzOfWheel (organ::wheelOfKey (60)))) < 0.05);
}

TEST_CASE ("each drawbar adds its overtone, in steps of 3 dB", "[dsp][organ]")
{
    for (int bar = 1; bar <= 9; ++bar)
    {
        INFO ("drawbar " << bar);
        const double hz = organ::hzOfWheel (organ::wheelOfKey (55 + organ::drawbarSteps[(std::size_t) bar - 1]));
        const auto levelOf = [&] (float value)
        {
            auto device = withDrawbars ({ { bar, value } });
            return Spectrum (hold (*device, 55), 48000, 4096).levelDb (hz);
        };
        const double full = levelOf (8);
        CHECK (full > -20);
        CHECK (std::abs (full - levelOf (5) - 9) < 0.1);
        CHECK (levelOf (0) < full - 90);
    }
}

TEST_CASE ("the organ runs out of wheels and repeats an octave", "[dsp][organ]")
{
    const auto levelAt = [] (float foldback, float key, double hz)
    {
        auto device = withDrawbars ({ { 9, 8 } }, { { "foldback", foldback } });
        return Spectrum (hold (*device, key), 48000, 4096).levelDb (hz);
    };
    const double high = pitchToHz (84 + 36), folded = organ::hzOfWheel (organ::wheelOfKey (84 + 24));
    CHECK (levelAt (1, 84, folded) > -20);
    CHECK (levelAt (1, 84, high) < -80);
    CHECK (levelAt (0, 84, high) > -20);
}

TEST_CASE ("percussion speaks only when no other key is down, and dies away", "[dsp][organ]")
{
    const auto run = [] (bool isLegato)
    {
        auto device = withDrawbars ({ { 3, 8 } }, { { "percussion", 2 }, { "percussionLevel", 100 }, { "percussionDecay", 300 }, { "click", 0 } });
        const auto audio = isLegato ? play (*device, 96000, std::array { on (0, 1, 48), on (48000, 2, 60) }) : play (*device, 96000, std::array { on (0, 1, 48), off (40000, 1), on (48000, 2, 60) });
        const auto third = [&] (std::size_t from)
        {
            const std::vector<float> part (audio.left.begin() + (std::ptrdiff_t) from, audio.left.begin() + (std::ptrdiff_t) from + 4096);
            return Spectrum (part, 48000).levelDb (3 * pitchToHz (60));
        };
        return std::pair { third (48000), third (78000) };
    };
    const auto alone = run (false), legato = run (true);
    CHECK (alone.first > legato.first + 25);
    CHECK (alone.first > alone.second + 30);
}

TEST_CASE ("contacts click, more so the faster they speak", "[dsp][organ]")
{
    const auto highs = [] (float click)
    {
        auto device = withDrawbars ({ { 1, 8 }, { 2, 8 }, { 3, 8 } }, { { "click", click } });
        const auto audio = play (*device, 2048, std::array { on (900, 1, 48) }).left;
        const auto levels = windowedSpectrum (audio, 12);
        double power = 0;
        for (std::size_t i = 2000 * 2048 / 48000; i < levels.size(); ++i) power += levels[i] * levels[i];
        return 10 * std::log10 (power);
    };
    CHECK (highs (100) > highs (40) + 6);
    CHECK (highs (40) > highs (0) + 4);
}

TEST_CASE ("keys that share a wheel add up, and a bent key leaves the wheels", "[dsp][organ]")
{
    // The octave of one key is the note of another, on the same wheel and so always in step with it.
    auto device = withDrawbars ({ { 3, 8 }, { 4, 8 } });
    const auto both = play (*device, 72000, std::array { on (0, 1, 48), on (0, 2, 60) }).left;
    const double shared = Spectrum (both, 48000, 4096).levelDb (organ::hzOfWheel (organ::wheelOfKey (60)));
    device = withDrawbars ({ { 3, 8 }, { 4, 8 } });
    const double single = Spectrum (hold (*device, 60), 48000, 4096).levelDb (organ::hzOfWheel (organ::wheelOfKey (60)));
    CHECK (std::abs (shared - single - 6.02) < 0.1);

    device = withDrawbars ({ { 3, 8 } });
    auto bent = on (0, 1, 60);
    bent.bendSemitones = 0.5f;
    CHECK (std::abs (centsBetween (partialHz (play (*device, 72000, std::array { bent }).left, 269, 60), pitchToHz (60)) - 50) < 1);
}

TEST_CASE ("the scanner bends the pitch, more with each step", "[dsp][organ]")
{
    const auto swing = [] (float kind)
    {
        auto device = withDrawbars ({ { 3, 8 } }, { { "vibrato", kind }, { "click", 0 } });
        const auto audio = hold (*device, 72);
        double least = 200, most = 0;
        for (std::size_t at = 12000; at < 60000; at += 480)
        {
            const double pitch = pitchOf (audio, at, 480);
            least = std::min (least, pitch);
            most = std::max (most, pitch);
        }
        return 100 * (most - least);
    };
    CHECK (swing (0) < 0.5);
    CHECK (swing (1) > 8);
    CHECK (swing (2) > swing (1) * 1.5);
    CHECK (swing (3) > swing (2) * 1.3);
    CHECK (swing (3) < 120);
}

TEST_CASE ("the organ is clean at every rate, and silent once its keys are up", "[dsp][organ]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        INFO ("at " << rate);
        auto device = withDrawbars ({ { 3, 8 } }, { { "drive", 18 }, { "click", 0 } }, rate);
        const auto audio = play (*device, (std::size_t) rate * 2, std::array { on (0, 1, 88) }).left;
        const std::vector<float> part (audio.begin() + 12000, audio.begin() + 12000 + 32768);
        const double hz = organ::hzOfWheel (organ::wheelOfKey (88));
        const Spectrum spectrum (part, rate);
        CHECK (spectrum.worstSpurDb (hz, 40, 18000) - spectrum.levelDb (hz) < -65);
    }

    auto device = modeled (make, { { "leakage", 100 } });
    const auto audio = play (*device, 96000, std::array { on (0, 1, 48), on (100, 2, 60), off (24000, 1), off (24000, 2) }).left;
    CHECK (levelBetween (audio, 1.2, 2) < -100);
}

TEST_CASE ("a held key goes over to other wheels without a click", "[dsp][organ]")
{
    const std::initializer_list<Setting> quiet { { "click", 0 } };
    const auto click = [&] (std::string_view id, float value, float key, int bar)
    {
        INFO (id << " to " << value);
        auto device = withDrawbars ({ { bar, 8.0f } }, quiet);
        CHECK (clickAt (withStep (*device, id, value, key), 24064) < 2.5);
    };

    for (float steps : { 1.0f, 2.0f, 12.0f, -5.0f }) click ("transpose", steps, 48, 3);
    for (float cents : { 49.0f, 60.0f, 100.0f }) click ("tune", cents, 48, 3);
    click ("foldback", 0, 90, 9);
}

TEST_CASE ("drive of the organ opens without a click", "[dsp][organ]")
{
    auto device = withDrawbars ({ { 3, 8.0f } }, { { "click", 0 } });
    CHECK (clickAt (withStep (*device, "drive", 0.5f), 24064) < 2);
}

TEST_CASE ("new notes of the organ feel the pressure that is there", "[dsp][organ]")
{
    auto device = withDrawbars ({ { 3, 8.0f } });
    CHECK (swingFromPressure (*device) > 40);
    device->reset();
    CHECK (swingFromPressure (*device, 0) < 10);
}

TEST_CASE ("a driven organ folds nothing back that one could hear", "[dsp][organ]")
{
    // By the wheel's own pitch: it is a little off, and far up in the overtones that is more than a bin.
    const auto spurs = [] (float key, float drive, double rate)
    {
        const int wheel = organ::wheelOfKey ((int) key) + organ::drawbarSteps[2];
        auto device = withDrawbars ({ { 3, 8.0f } }, { { "click", 0 }, { "drive", drive } }, rate);
        const auto audio = hold (*device, key, 16384 + 65536);
        const Spectrum spectrum (audio, rate, 16384);
        return spectrum.worstSpurDb (organ::hzOfWheel (wheel), 60, 20000) - spectrum.levelDb (organ::hzOfWheel (wheel));
    };

    for (double rate : { 44100.0, 48000.0 })
    {
        INFO (rate);
        for (float key : { 60.0f, 72.0f, 84.0f }) { INFO (key); CHECK (spurs (key, 36, rate) < -110); }
        CHECK (spurs (93, 36, rate) < -75);
        CHECK (spurs (105, 20, rate) < -110);
    }
}
