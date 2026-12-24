#include "StruckTests.h"
#include "dsp/devices/mallet/MalletDevice.h"
#include "dsp/devices/mallet/MalletModels.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;

namespace
{
enum Model { marimba, vibraphone, xylophone, glockenspiel, kalimba, musicBox, tubularBells, churchBell, glass, steelDrum, harp, nylon, steel, zither, violin, numModels };

std::unique_ptr<Processor> make()       { return std::make_unique<MalletDevice>(); }

Stereo note (std::initializer_list<Setting> settings, float pitch, float velocity, double seconds = 1.6, double rate = 48000)
{
    auto device = modeled (make, settings, rate);
    return play (*device, (std::size_t) (seconds * rate), std::array { on (0, 1, pitch, velocity) });
}
}

TEST_CASE ("the mallets pass the common checks", "[dsp][mallet]")       { checkCommon (make); }

TEST_CASE ("no mallet setting clicks when stepped", "[dsp][mallet]")
{
    constexpr std::string_view jumps[] { "transpose", "tune" };
    constexpr Setting ringing[] { { "model", vibraphone }, { "motorDepth", 30 } };
    checkNoClicks (make, jumps, ringing);
}

TEST_CASE ("every model plays the note, over the keys it has", "[dsp][mallet]")
{
    for (int model = 0; model < numModels; ++model)
        for (float pitch : { 48.0f, 60.0f, 79.0f })
        {
            INFO (mallet::modelNames[(std::size_t) model] << ", key " << pitch);
            const double hz = pitchToHz (pitch);
            const auto audio = note ({ { "model", (float) model }, { "stiffness", 50 } }, pitch, 0.6f).left;

            // Nothing in a tube plays the note one hears; its octave does.
            const double wanted = model == tubularBells ? 2 * hz : hz;
            CHECK (std::abs (centsBetween (partialHz (audio, wanted, 40, 0.02), wanted)) < 4);
        }
}

TEST_CASE ("the overtones lie where those of the real instruments do", "[dsp][mallet]")
{
    const auto check = [] (Model model, std::initializer_list<double> ratios)
    {
        const auto audio = note ({ { "model", (float) model }, { "hardness", 100 }, { "tone", 80 }, { "position", 60 }, { "noise", 0 } }, 55, 0.9f).left;
        for (double ratio : ratios)
        {
            INFO (mallet::modelNames[model] << ", " << ratio);
            CHECK (std::abs (centsBetween (partialHz (audio, ratio * pitchToHz (55), 60, 0.01), ratio * pitchToHz (55))) < 12);
        }
    };

    check (marimba, { 1, 3.98, 9.9 });              // arched bars, tuned two octaves up
    check (xylophone, { 1, 3, 6.1 });               // and to a twelfth
    check (glockenspiel, { 1, 2.756, 5.404 });      // an even bar, free at both ends
    check (musicBox, { 1, 6.267, 17.55 });          // the same, held at one end
    check (churchBell, { 0.5, 1, 1.2, 1.5, 2, 3 }); // hum, prime, minor third, fifth, nominal and twelfth
    check (tubularBells, { 2, 2.988, 4.173 });      // the squares of 9, 11 and 13
}

TEST_CASE ("stiffness moves the overtones of a string up as theory says", "[dsp][mallet]")
{
    const double hz = pitchToHz (48);
    for (float stiffness : { 20.0f, 50.0f, 80.0f })
    {
        INFO ("stiffness " << stiffness);
        const auto audio = note ({ { "model", steel }, { "hardness", 90 }, { "stiffness", stiffness }, { "tone", 90 }, { "position", 85 }, { "body", 0 }, { "noise", 0 } }, 48, 0.9f).left;
        const double b = 9.0e-5 * std::exp2 (-1.1) * std::exp2 (9 * (stiffness * 0.01 - 0.5));

        for (int n : { 1, 5, 14, 20 })
        {
            const double expected = n * hz * std::sqrt ((1 + b * n * n) / (1 + b));
            CHECK (std::abs (centsBetween (partialHz (audio, expected, 20, 0.02), expected)) < 2);
        }
    }
}

TEST_CASE ("a string that is plucked in the middle has no even overtones", "[dsp][mallet]")
{
    const auto evens = [] (float position)
    {
        const auto audio = note ({ { "model", nylon }, { "position", position }, { "body", 0 }, { "noise", 0 } }, 52, 0.7f, 1).left;
        const std::vector<float> part (audio.begin() + 2400, audio.begin() + 2400 + 32768);
        const Spectrum spectrum (part, 48000);
        return spectrum.levelDb (2 * pitchToHz (52)) - spectrum.levelDb (3 * pitchToHz (52));
    };
    CHECK (evens (0) < -40);
    CHECK (evens (50) > 0);
}

TEST_CASE ("hard mallets and strokes are brighter, and soft ones hardly quieter", "[dsp][mallet]")
{
    for (int model = 0; model < numModels; ++model)
    {
        INFO (mallet::modelNames[(std::size_t) model]);
        const auto brightness = [model] (float hardness, float velocity)
        {
            const auto audio = note ({ { "model", (float) model }, { "hardness", hardness }, { "noise", 0 } }, 60, velocity, 0.5).left;
            const auto levels = windowedSpectrum (audio, 6);
            double sum = 0, power = 0;
            for (std::size_t i = 1; i < levels.size(); ++i)
            {
                sum += (double) i * levels[i];
                power += levels[i];
            }
            return sum / power;
        };
        CHECK (brightness (90, 0.6f) > brightness (15, 0.6f) * 1.1);
        CHECK (brightness (40, 1.0f) > brightness (40, 0.2f) * 1.01);

        const auto loudness = [model] (float hardness) { return levelBetween (note ({ { "model", (float) model }, { "hardness", hardness } }, 60, 0.6f, 0.4).left, 0.02, 0.3); };
        CHECK (std::abs (loudness (90) - loudness (15)) < 7);
    }
}

TEST_CASE ("aluminum rings, wood doesn't", "[dsp][mallet]")
{
    const auto fall = [] (int model) { const auto a = note ({ { "model", (float) model } }, 60, 0.7f, 2).left; return levelBetween (a, 0.1, 0.2) - levelBetween (a, 1.1, 1.2); };
    CHECK (fall (marimba) > 25);
    CHECK (fall (vibraphone) < 6);
}

TEST_CASE ("the motor of the vibraphone moves the note more than its overtones", "[dsp][mallet]")
{
    const auto audio = note ({ { "model", vibraphone }, { "motorDepth", 80 }, { "motorRate", 4 }, { "tone", 100 } }, 57, 0.8f, 1.5).left;
    double least = 100, most = -100;
    for (double t = 0.3; t < 1.2; t += 0.02)
    {
        const double now = levelBetween (audio, t, t + 0.02);
        least = std::min (least, now);
        most = std::max (most, now);
    }
    CHECK (most - least > 8);
    CHECK (most - least < 20);
}

TEST_CASE ("notes end with their keys unless they are let ring", "[dsp][mallet]")
{
    for (int model : { vibraphone, harp })
        for (float ring : { 0.0f, 1.0f })
        {
            INFO (mallet::modelNames[(std::size_t) model] << (ring > 0 ? " rings" : " is damped"));
            auto device = modeled (make, { { "model", (float) model }, { "ring", ring }, { "release", 300 }, { "width", 0 } });
            const auto audio = play (*device, 96000, std::array { on (0, 1, 60), off (24000, 1) }).left;
            const double change = levelBetween (audio, 0.9, 1.0) - levelBetween (audio, 0.4, 0.5);
            CHECK ((ring > 0 ? change > -20 : change < -55));
            CHECK (clickAt (audio, 24000) < 2);
        }
}

TEST_CASE ("bars that are struck again or stolen don't click", "[dsp][mallet]")
{
    for (int model : { vibraphone, churchBell, harp })
    {
        INFO (mallet::modelNames[(std::size_t) model]);
        const std::initializer_list<Setting> quiet { { "model", (float) model }, { "noise", 0 }, { "hardness", 0 }, { "voices", 1 }, { "tone", 20 } };
        for (float pitch : { 48.0f, 55.0f })
        {
            auto device = modeled (make, quiet);
            CHECK (clickAt (play (*device, 48000, std::array { on (0, 1, 48), on (24000, 2, pitch, 0.1f) }).left, 24000) < 2.5);
        }
    }
}

TEST_CASE ("the mallets sound the same at every sample rate", "[dsp][mallet]")
{
    for (int model : { marimba, glockenspiel, churchBell, steel })
    {
        INFO (mallet::modelNames[(std::size_t) model]);
        const auto at = [model] (double rate) { return note ({ { "model", (float) model }, { "noise", 0 } }, 60, 0.8f, 1, rate).left; };
        const auto reference = at (48000);

        for (double rate : { 44100.0, 96000.0, 192000.0 })
        {
            const auto other = at (rate);
            CHECK (std::abs (levelBetween (other, 0.05, 0.5, rate) - levelBetween (reference, 0.05, 0.5)) < 0.3);
        }
    }
}

TEST_CASE ("a bar that still rings fades when another model is struck in its place", "[dsp][mallet]")
{
    auto device = modeled (make, { { "model", (float) vibraphone }, { "noise", 0 }, { "hardness", 0 }, { "tone", 20 } });
    auto audio = play (*device, 24064, std::array { on (0, 1, 48) }).left;
    set (*device, "model", (float) marimba);
    const auto after = play (*device, 24064, std::array { on (0, 2, 48, 0.05f) }).left;
    audio.insert (audio.end(), after.begin(), after.end());
    CHECK (clickAt (audio, 24064) < 2.5);
}

TEST_CASE ("the motor moves the notes of strings too", "[dsp][mallet]")
{
    const auto swing = [] (float depth)
    {
        const auto audio = note ({ { "model", (float) harp }, { "motorDepth", depth }, { "motorRate", 4 }, { "tone", 0 } }, 60, 0.8f, 1.5).left;
        double most = 0;
        for (double t = 0.3; t < 1.2; t += 0.02) most = std::max (most, std::abs (levelBetween (audio, t, t + 0.02) - levelBetween (audio, t + 0.12, t + 0.14)));
        return most;
    };
    CHECK (swing (90) > swing (0) + 5);
}

TEST_CASE ("dampers stop the mallets as quickly at every sample rate", "[dsp][mallet]")
{
    const auto fall = [] (double rate)
    {
        auto device = modeled (make, { { "model", (float) vibraphone }, { "ring", 0 }, { "release", 60 } }, rate);
        const auto audio = play (*device, (std::size_t) rate, std::array { on (0, 1, 60), off ((int) (0.5 * rate), 1) }).left;
        return levelBetween (audio, 0.5, 0.52, rate) - levelBetween (audio, 0.46, 0.48, rate);
    };
    const double usual = fall (48000);
    for (double rate : { 44100.0, 96000.0, 192000.0 }) CHECK (std::abs (fall (rate) - usual) < 0.7);
}

TEST_CASE ("new notes of the mallets feel the pressure that is there", "[dsp][mallet]")
{
    auto device = modeled (make, { { "model", (float) vibraphone }, { "noise", 0 }, { "hardness", 0 }, { "tone", 0 } });
    CHECK (swingFromPressure (*device) > 40);
    device->reset();
    CHECK (swingFromPressure (*device, 0) < 10);
}
