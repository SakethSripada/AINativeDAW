#include "LevelTools.h"
#include "SampleTests.h"
#include "dsp/core/Sine.h"
#include "dsp/devices/bass808/Bass808.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Type = NoteEvent::Type;

namespace
{
/** A plain sine that hardly decays, for measuring. */
std::unique_ptr<Processor> steady (double rate = 48000)
{
    auto device = prepared (Bass808Device::create, { rate, 512 });

    for (Setting s : { Setting { "punch", 0 }, { "click", 0 }, { "shape", 0 }, { "harmonics", 0 }, { "drive", 0 }, { "decay", 20000 },
                       { "velocity", 0 }, { "keepLevel", 0 }, { "tone", 20000 } })
        set (*device, s.id, s.value);

    device->reset();
    return device;
}

std::vector<float> render (Processor& device, std::vector<NoteEvent> events, std::size_t length)
{
    Stereo audio (length);
    run (device, audio, 256, events);
    CHECK (audio.left == audio.right);
    return audio.left;
}
}

TEST_CASE ("808 passes the common checks", "[bass808]")
{
    checkCommon (Bass808Device::create);

    const Setting settings[] { { "decay", 20000 }, { "drive", 12 }, { "drop", 0 } };
    const std::string_view unsteady[] { "transpose", "decay" };         // pitch moves, or the note runs out
    checkNoClicks (Bass808Device::create, unsteady, settings);
}

TEST_CASE ("the fast sine is accurate", "[bass808]")
{
    double worst = 0;

    for (int i = -30000; i < 30000; ++i)
        worst = std::max (worst, std::abs (sineOfTurns (i / 10007.0) - std::sin (twoPi * i / 10007.0)));

    CHECK (20 * std::log10 (worst) < -130);
}

TEST_CASE ("808 notes are in tune from 25 to 200 Hz", "[bass808]")
{
    double worst = 0;

    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (float pitch : { 19.35f, 24.0f, 28.0f, 33.0f, 40.0f, 55.35f })
        {
            auto device = prepared (Bass808Device::create, { rate, 512 });
            set (*device, "decay", 20000);
            const auto output = render (*device, { { Type::on, 0, 1, pitch } }, (std::size_t) (rate * 2));
            const double hz = pitchToHz (pitch);
            worst = std::max (worst, std::abs (centsBetween (measureHz (std::span (output).subspan (output.size() / 4), rate, hz), hz)));
        }

    INFO ("worst " << worst << " cents");
    CHECK (worst < 0.1);
}

TEST_CASE ("808 slides land in time without disturbing the wave", "[bass808]")
{
    for (float curve : { -50.0f, 0.0f, 50.0f })
    {
        auto device = steady();
        set (*device, "glideCurve", curve);
        const int from = 24000, length = 9601;
        const auto output = render (*device, { { Type::on, 0, 1, 57 }, { Type::slide, from, 1, 69, 0.8f, 0, (float) length / 48000.0f } }, 96000);
        const std::span x (output);
        const double cents = centsBetween (measureHz (x.subspan (from + length, 4800), 48000, 440), 440);
        INFO ("after landing: " << cents << " cents");
        CHECK (std::abs (cents) < 0.5);
        CHECK (roughness (x.subspan (12000)) <= roughness (x.subspan (from + length + 480)) * 1.01f);
        CHECK (measureHz (x.subspan (from + length - 960, 960), 48000, 430) < 439.5);
    }
}

TEST_CASE ("overlapping 808 notes bend, separate ones strike again", "[bass808]")
{
    auto device = steady();
    set (*device, "attack", 20);
    auto output = render (*device, { { Type::on, 0, 1, 33 }, { Type::on, 24000, 2, 45 }, { Type::off, 60000, 2 } }, 96000);
    const std::span x (output);
    CHECK (std::abs (centsBetween (measureHz (x.subspan (36000, 20000), 48000, 110), 110)) < 0.1);
    CHECK (std::abs (centsBetween (measureHz (x.subspan (70000, 24000), 48000, 55), 55)) < 0.1);
    CHECK (roughness (x.subspan (4000)) <= roughness (x.subspan (36000, 20000)) * 1.1f);

    // With the previous key up, the note starts afresh at its own pitch.
    set (*device, "attack", 0.5f);
    device->reset();
    output = render (*device, { { Type::on, 0, 1, 33 }, { Type::off, 20000, 1 }, { Type::on, 24000, 2, 45 } }, 60000);
    device->reset();
    const auto alone = render (*device, { { Type::on, 24000, 2, 45 } }, 60000);
    Stereo a (60000), b (60000);
    a.left = output;
    b.left = alone;
    CHECK (differenceDb (a, b, 31000) < -100.0);
}

TEST_CASE ("striking an 808 again doesn't click", "[bass808]")
{
    for (float retrigger : { 0.0f, 1.0f })
    {
        auto device = steady();
        set (*device, "retrigger", retrigger);
        set (*device, "glideMode", 0);
        set (*device, "attack", 5);
        std::vector<NoteEvent> events;

        for (int i = 0; i < 12; ++i)
            events.push_back ({ Type::on, i * 7919, i, 33 });

        const auto output = render (*device, events, 96000);
        INFO ("roughness " << roughness (output));
        CHECK (roughness (output) < 0.002f);        // a hard cut of this wave scores 0.7
    }
}

TEST_CASE ("identical 808 notes are bit-identical", "[bass808]")
{
    auto device = prepared (Bass808Device::create);
    set (*device, "decay", 100);
    const auto output = render (*device, { { Type::on, 0, 1, 33 }, { Type::on, 48000, 2, 40 }, { Type::off, 48001, 1 }, { Type::off, 50000, 2 },
                                           { Type::on, 72000, 3, 33 }, { Type::off, 73000, 3 }, { Type::on, 120000, 4, 33 }, { Type::off, 121000, 4 } }, 144000);
    CHECK (output[72001] != 0.0f);
    CHECK (std::equal (output.begin() + 72000, output.begin() + 96000, output.begin() + 120000));
}

TEST_CASE ("a clean 808 is clean, and drive doesn't alias", "[bass808]")
{
    auto device = steady();
    const auto clean = render (*device, { { Type::on, 0, 1, 33 } }, 65536 + 9600);
    const double fundamental[] { 55.0 };
    INFO ("THD+N " << worstSpurDb (std::span (clean).last (65536), 48000, fundamental) << " dB");
    CHECK (worstSpurDb (std::span (clean).last (65536), 48000, fundamental) < -100.0);

    for (float curve : { 0.0f, 1.0f, 2.0f })
        for (float shape : { 0.0f, 100.0f })
        {
            const float pitch = 55;             // no aliases land on harmonics, unlike 200 Hz
            const double hz = pitchToHz (pitch);
            device = steady();
            set (*device, "driveCurve", curve);
            set (*device, "drive", 18);
            set (*device, "shape", shape);
            device->reset();
            const auto driven = render (*device, { { Type::on, 0, 1, pitch } }, 65536 + 9600);
            std::vector<double> harmonicSeries;

            for (double f = 0; f < 24000; f += hz)
                harmonicSeries.push_back (f);

            const double alias = worstSpurDb (std::span (driven).last (65536), 48000, harmonicSeries);
            INFO ("curve " << curve << ", shape " << shape << ": alias " << alias << " dB");
            CHECK (alias < (curve < 2.0f ? -90.0 : -70.0));     // hard clipping needs oversampling to go lower
        }
}

TEST_CASE ("the drive stage is flat when clean", "[bass808]")
{
    Drive drive;
    double worst = 0;

    for (double hz : { 50.0, 1000.0, 5000.0, 10000.0, 15000.0, 20000.0 })
    {
        std::vector<float> output;

        for (int i = 0; i < 48000; ++i)
            output.push_back ((float) drive.process (0.5 * std::sin (twoPi * hz * i / 48000), 0, Drive::Curve::soft));

        worst = std::max (worst, std::abs (levelAt (output, hz, 48000) + 6.0206));
    }

    INFO ("worst " << worst << " dB");
    CHECK (worst < 0.8);
}

TEST_CASE ("no 808 setting leaves DC behind", "[bass808]")
{
    auto device = prepared (Bass808Device::create);
    set (*device, "driveCurve", 1);
    set (*device, "drive", 24);
    set (*device, "phase", 90);
    device->reset();
    const auto output = render (*device, { { Type::on, 0, 1, 40.35f } }, 96000);
    double sum = 0, weight = 0;

    for (std::size_t i = 24000; i < output.size(); ++i)
    {
        const double w = kaiserWindow (2.0 * (double) (i - 24000) / 72000 - 1.0, 12.0);
        sum += w * output[i];
        weight += w;
    }

    INFO ("DC " << 20 * std::log10 (std::abs (sum / weight)) << " dB");
    CHECK (20 * std::log10 (std::abs (sum / weight)) < -80.0);
}

TEST_CASE ("harmonics make low notes audible on small speakers", "[bass808]")
{
    const auto levelAbove150Hz = [] (float harmonics)
    {
        auto device = steady();
        set (*device, "harmonics", harmonics);
        device->reset();
        const auto output = render (*device, { { Type::on, 0, 1, 28 } }, 48000);
        Svf a, b;
        const auto filter = Svf::Coefficients::highPass (150, 0.7071, 48000);
        double energy = 0;

        for (std::size_t i = 0; i < output.size(); ++i)
            if (const double y = b.process (a.process (output[i], filter), filter); i > 12000)
                energy += y * y;

        return 10 * std::log10 (energy / 36000);
    };

    CHECK (levelAbove150Hz (100) > levelAbove150Hz (0) + 20.0);
}

TEST_CASE ("808: reports how long it rings on", "[bass808]")
{
    for (float mode : { 0.0f, 1.0f })
        for (float decay : { 300.0f, 1800.0f })
        {
            auto device = Bass808Device::create();
            set (*device, "mode", mode);
            set (*device, "decay", decay);
            set (*device, "release", 200);
            device->prepare ({});

            Stereo audio (48000 * 4);
            const NoteEvent events[] { { NoteEvent::Type::on, 0, 1, 36, 1.0f }, { NoteEvent::Type::off, 4800, 1, 36 } };
            run (*device, audio, 512, events);
            const double heard = lastAbove (audio, -85) - (mode == 0.0f ? 0.1 : 0.0);           // from the end of the note
            INFO ("mode " << mode << " decay " << decay << " heard for " << heard << " s, reported " << device->tailSeconds());
            CHECK (device->tailSeconds() >= heard);
            CHECK (device->tailSeconds() < heard + 0.6);
        }
}
