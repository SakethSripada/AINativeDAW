#include "StruckTests.h"
#include "dsp/devices/rotary/RotaryDevice.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

namespace
{
std::unique_ptr<Processor> make()       { return std::make_unique<RotaryDevice>(); }

Stereo through (Processor& device, double hz, double seconds, std::span<const NoteEvent> events = {})
{
    auto audio = sine (hz, 0.2f, 48000, (std::size_t) (seconds * 48000));
    run (device, audio, 512, events);
    return audio;
}

/** How often the level of one side rises and falls in a second. */
double turnsPerSecond (const std::vector<float>& audio, double from, double to)
{
    std::vector<double> levels;
    for (double t = from; t < to; t += 0.005) levels.push_back (rms (audio, (std::size_t) (t * 48000), (std::size_t) ((t + 0.02) * 48000)));
    double mean = 0;
    for (double l : levels) mean += l / (double) levels.size();

    double best = 0, bestPower = 0;
    for (double hz = 0.3; hz < 12; hz += 0.02)
    {
        std::complex<double> sum = 0;
        for (std::size_t i = 0; i < levels.size(); ++i)
            sum += (levels[i] - mean) * (0.5 - 0.5 * std::cos (twoPi * (double) i / (double) levels.size())) * std::polar (1.0, -twoPi * hz * 0.005 * (double) i);
        if (std::abs (sum) > bestPower) { bestPower = std::abs (sum); best = hz; }
    }
    return best;
}
}

TEST_CASE ("the rotary speaker passes the common checks", "[dsp][rotary]")      { checkCommon (make); }
TEST_CASE ("no rotary speaker setting clicks when stepped", "[dsp][rotary]")    { checkNoClicks (make); }

TEST_CASE ("horn and drum turn at their own speeds", "[dsp][rotary]")
{
    auto device = modeled (make, { { "speed", 1 }, { "distance", 0 }, { "room", 0 }, { "drive", 0 } });
    CHECK (std::abs (turnsPerSecond (through (*device, 3000, 4).left, 0.2, 3.8) - 6.7) < 0.1);
    device->reset();
    CHECK (std::abs (turnsPerSecond (through (*device, 200, 4).left, 0.2, 3.8) - 5.7) < 0.1);
}

TEST_CASE ("the pitch of the horn swings as far as its speed says", "[dsp][rotary]")
{
    auto device = modeled (make, { { "speed", 1 }, { "distance", 100 }, { "room", 0 }, { "drive", 0 } });
    const auto audio = through (*device, 2500, 2).left;
    double least = 1000, most = 0;
    for (std::size_t at = 24000; at < 72000; at += 96)
    {
        const double pitch = pitchOf (audio, at, 192);
        least = std::min (least, pitch);
        most = std::max (most, pitch);
    }

    // A mouth 19 cm from the axis moves at 8 m/s, against 343 m/s of sound.
    const double expected = 1200 * std::log2 ((1 + twoPi * 6.7 * 0.19 / 343) / (1 - twoPi * 6.7 * 0.19 / 343));
    CHECK (std::abs (100 * (most - least) - expected) < 0.15 * expected);
}

TEST_CASE ("the horn is up to speed long before the drum, and the wheel switches", "[dsp][rotary]")
{
    auto device = make();
    const auto speedAfter = [&] (double seconds)
    {
        device = modeled (make, {});
        NoteEvent up;
        up.type = Type::wheel;
        up.value = 1;
        (void) through (*device, 440, seconds, std::array { up });
        return std::pair { device->meterValue (2), device->meterValue (3) };
    };

    CHECK (std::abs (speedAfter (0.001).first - 0.8f) < 0.1f);
    CHECK (speedAfter (1).first > 6.2f);
    CHECK (speedAfter (1).second < 3.5f);
    CHECK (speedAfter (5).second > 5.3f);
}

TEST_CASE ("the cabinet keeps the level, whatever the drive", "[dsp][rotary]")
{
    for (float drive : { 0.0f, 12.0f, 30.0f })
        for (float speed : { 0.0f, 1.0f })
        {
            INFO ("drive " << drive << ", speed " << speed);
            auto device = modeled (make, { { "drive", drive }, { "speed", speed }, { "highCut", 20000 } });
            auto audio = noise (0.25f, 96000);
            const double before = decibels (rms (audio.left, 0, 96000));
            for (std::size_t i = 0; i < audio.size(); ++i) audio.right[i] = audio.left[i];
            run (*device, audio, 512);
            CHECK (std::abs (levelBetween (audio.left, 0.2, 2) - before) < 3.5);
        }
}
