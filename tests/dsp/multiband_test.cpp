#include "LevelTools.h"
#include "PinnedDevice.h"
#include "Spectrum.h"
#include "dsp/devices/multiband/MultibandDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
const Factory create = [] { return std::unique_ptr<Processor> (new MultibandDevice); };

/** Settings for every band. The names have to outlive the call. */
void setAll (Processor& device, std::string_view id, float value)
{
    for (int b = 1; b <= multiband::maxBands; ++b)
        set (device, "b" + std::to_string (b) + "." + std::string (id), value);
}

std::unique_ptr<Processor> neutral (float bands)
{
    auto device = create();
    set (*device, "bands", bands);
    setAll (*device, "ratio", 1);
    device->prepare ({});
    return device;
}
}

TEST_CASE ("multiband: common checks", "[multiband]")
{
    checkCommon (create);
    checkCommon (pinned (create, { { "bands", 5.0f }, { "b1.lowRatio", 4.0f }, { "b6.lowRatio", 4.0f } }));
    checkCommon (pinned (create, { { "bands", 0.0f } }));

    // Without the input, whose jump of 48 dB reaches the bands as a loud hit.
    const Setting lifting[] { { "b1.lowRatio", 3 }, { "b2.lowRatio", 3 }, { "b1.lowThreshold", -20 }, { "b2.lowThreshold", -20 } };
    const std::string_view jump[] { "input" };
    checkNoClicks (create, jump);
    checkNoClicks (create, jump, lifting);
}

TEST_CASE ("multiband: at rest the bands add up to a flat response", "[multiband]")
{
    for (float bands : { 0.0f, 1.0f, 2.0f, 5.0f })
    {
        auto device = neutral (bands);
        INFO (bands + 1 << " bands");
        for (double hz : { 30.0, 88.0, 120.0, 500.0, 2500.0, 6000.0, 10000.0, 19000.0 })
            CHECK (responseDb (*device, hz, 48000) == Approx (0).margin (0.01));
    }
}

TEST_CASE ("multiband: each band follows its curve", "[multiband]")
{
    // The middle of each of three bands, with both thresholds.
    for (const auto& [band, hz] : { std::pair { 1, 40.0 }, std::pair { 2, 600.0 }, std::pair { 3, 9000.0 } })
        for (const auto& [level, expected] : { std::pair { -10.0f, -25.0 }, { -20.0f, -27.5 }, { -40.0f, -40.0 }, { -58.0f, -52.0 } })
        {
            auto device = create();
            setAll (*device, "knee", 0);
            setAll (*device, "threshold", -30);
            setAll (*device, "ratio", 4);
            setAll (*device, "lowThreshold", -50);
            setAll (*device, "lowRatio", 4);
            setAll (*device, "attack", 5);
            set (*device, "b" + std::to_string (band) + ".solo", 1);       // the others lift what little of the tone they get
            device->prepare ({});
            auto audio = sine (hz, dbToGain (level), 48000, 96000);
            run (*device, audio, 512);
            INFO ("band " << band << " at " << level << " dB");
            CHECK (levelAt (std::vector<float> (audio.left.begin() + 48000, audio.left.end()), hz, 48000) == Approx (expected).margin (0.2));
        }
}

TEST_CASE ("multiband: a loud band leaves the others alone", "[multiband]")
{
    auto device = create();
    setAll (*device, "threshold", -40);
    setAll (*device, "ratio", 20);
    device->prepare ({});

    auto audio = sine (40, 0.5f, 48000, 96000);
    const auto quiet = sine (5000, 0.004f, 48000, 96000);
    for (std::size_t i = 0; i < audio.size(); ++i) audio.left[i] = audio.right[i] = audio.left[i] + quiet.left[i];
    run (*device, audio, 512);
    CHECK (levelAt (std::vector<float> (audio.left.begin() + 48000, audio.left.end()), 5000, 48000) == Approx (gainToDb (0.004f)).margin (0.1));
    CHECK (device->meterValue (multiband::gainMeterOf (0)) < -20);
    CHECK (device->meterValue (multiband::gainMeterOf (2)) > -0.1);
}

TEST_CASE ("multiband: lifting quiet sound leaves noise where it is", "[multiband]")
{
    const auto lifted = [] (float db)
    {
        auto device = create();
        setAll (*device, "lowThreshold", -20);
        setAll (*device, "lowRatio", 100);
        device->prepare ({});
        auto audio = noise (dbToGain (db), 96000);
        const double before = rmsDb (audio, 1, 2);
        run (*device, audio, 512);
        return rmsDb (audio, 1, 2) - before;
    };
    CHECK (lifted (-90) < 6);
    CHECK (lifted (-40) > 10);
}

TEST_CASE ("multiband: amount scales decibels and time scales speed", "[multiband]")
{
    const auto reduction = [] (std::initializer_list<Setting> settings, double seconds)
    {
        auto device = preparedWith (create, settings);
        auto audio = sine (600, 0.5f, 48000, (std::size_t) (seconds * 48000));
        run (*device, audio, 480);
        return device->meterValue (multiband::gainMeterOf (1));
    };
    const float full = reduction ({ { "b2.ratio", 4 }, { "b2.attack", 50 } }, 2);
    CHECK (reduction ({ { "b2.ratio", 4 }, { "amount", 50 } }, 2) == Approx (0.5 * full).margin (0.05));
    CHECK (reduction ({ { "b2.ratio", 4 }, { "downward", 200 } }, 2) == Approx (2 * full).margin (0.1));
    CHECK (reduction ({ { "b2.ratio", 4 }, { "amount", 0 } }, 2) == Approx (0).margin (0.001));
    CHECK (reduction ({ { "b2.ratio", 4 }, { "b2.attack", 50 }, { "time", 20 } }, 0.05) == Approx (full).margin (0.3));
    CHECK (reduction ({ { "b2.ratio", 4 }, { "b2.attack", 50 }, { "time", 200 } }, 0.05) > 0.6 * full);
}

TEST_CASE ("multiband: a split can sweep under a tone without clicks", "[multiband]")
{
    auto device = neutral (2);
    auto audio = sine (600, 0.25f, 48000, 48000);

    for (int i = 0; i < 100; ++i)
    {
        // From 200 Hz to 2 kHz in 100 ms.
        const float along = std::clamp ((float) (i - 40) / 10.0f, 0.0f, 1.0f);
        set (*device, "split1", 200.0f * std::pow (10.0f, along));
        Block block { audio.left.data() + 480 * i, audio.right.data() + 480 * i, 480 };
        device->process (block);
    }

    // A tone through all-pass filters that move is still a tone with a little vibrato.
    const auto roughest = [&] (std::size_t from, std::size_t to)
    {
        float worst = 0;
        for (auto n = from; n < to; ++n) worst = std::max (worst, std::abs (audio.left[n] - 2 * audio.left[n - 1] + audio.left[n - 2]));
        return worst;
    };
    CHECK (roughest (18000, 30000) < 1.2f * roughest (4800, 18000));
}

TEST_CASE ("multiband: splits stay in order and apart", "[multiband]")
{
    std::vector<float> values;
    for (auto& p : multiband::parameterTable()) values.push_back (p.defaultValue);
    values[multiband::indexOf (multiband::Global::split1)] = 20000;
    values[multiband::indexOf (multiband::Global::split2)] = 20;
    const auto splits = multiband::splitsFrom (values, 6);
    for (std::size_t i = 1; i < splits.size(); ++i) CHECK (splits[i] >= splits[i - 1] * 1.25f);
    CHECK (splits.back() <= 20001.0f);
}

TEST_CASE ("multiband: the sidechain moves only the bands that listen to it", "[multiband]")
{
    const auto device = preparedWith (create, { { "b1.threshold", -40 }, { "b1.ratio", 100 }, { "b2.threshold", -40 }, { "b2.ratio", 100 }, { "b2.sidechain", 0 } });
    auto audio = sine (600, 0.001f, 48000, 48000);
    auto key = sine (50, 0.5f, 48000, 48000);
    const auto mid = sine (600, 0.5f, 48000, 48000);
    for (std::size_t i = 0; i < key.size(); ++i) key.left[i] = key.right[i] = key.left[i] + mid.left[i];
    run (*device, audio, 512, {}, &key);
    CHECK (device->meterValue (multiband::gainMeterOf (0)) < -25);
    CHECK (device->meterValue (multiband::gainMeterOf (1)) > -0.1);
}

TEST_CASE ("multiband: linear phase adds up to the sound itself, later", "[multiband]")
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        INFO (rate);
        const auto still = pinned (create, { { "bands", 3.0f }, { "kind", 1.0f }, { "b1.ratio", 1.0f }, { "b2.ratio", 1.0f }, { "b3.ratio", 1.0f }, { "b4.ratio", 1.0f } });
        auto device = prepared (still, { rate, 512 });
        checkLatency (*device);
        device->reset();
        const auto input = noise (0.4f, 48000);
        auto output = input;
        run (*device, output, 512);
        const auto late = (std::size_t) device->latencySamples();
        float worst = 0;
        for (std::size_t n = late; n < input.size(); ++n) worst = std::max (worst, std::abs (output.left[n] - input.left[n - late]));
        CHECK (worst < 1.0e-5f);
    }
}

TEST_CASE ("multiband: every kind cuts at the splits and passes the common checks", "[multiband]")
{
    for (float kind : { 1.0f, 2.0f })
    {
        INFO ("kind " << kind);
        checkCommon (pinned (create, { { "bands", 3.0f }, { "kind", kind }, { "b1.lowRatio", 4.0f } }));

        // A band turned down by 12 dB leaves the others alone, and is halfway at its edges.
        auto device = prepared (pinned (create, { { "bands", 2.0f }, { "kind", kind }, { "split1", 200.0f }, { "split2", 4000.0f }, { "b1.ratio", 1.0f }, { "b2.ratio", 1.0f }, { "b3.ratio", 1.0f }, { "b2.gain", -12.0f } }));
        CHECK (responseDb (*device, 900, 48000) == Approx (-12).margin (0.7));
        CHECK (responseDb (*device, 25, 48000) == Approx (0).margin (0.3));
        CHECK (responseDb (*device, 18000, 48000) == Approx (0).margin (0.6));
        CHECK (responseDb (*device, 200, 48000) == Approx (-6).margin (2.2));
    }
}

TEST_CASE ("multiband: the dynamic equalizer at rest is the sound itself", "[multiband]")
{
    auto device = prepared (pinned (create, { { "bands", 5.0f }, { "kind", 2.0f }, { "b1.ratio", 1.0f }, { "b2.ratio", 1.0f }, { "b3.ratio", 1.0f }, { "b4.ratio", 1.0f }, { "b5.ratio", 1.0f }, { "b6.ratio", 1.0f } }));
    const auto input = noise (0.4f, 24000);
    auto output = input;
    run (*device, output, 512);
    CHECK (differenceDb (input, output) < -120);
}

TEST_CASE ("multiband: solo and mute choose what is heard", "[multiband]")
{
    const auto levelWith = [] (std::initializer_list<Setting> settings)
    {
        auto audio = sine (600, 0.01f, 48000, 48000);
        run (*preparedWith (create, settings), audio, 512);
        return rmsDb (audio, 0.5, 1.0);
    };
    CHECK (levelWith ({ { "b2.solo", 1 } }) == Approx (levelWith ({})).margin (0.1));
    CHECK (levelWith ({ { "b1.solo", 1 } }) < levelWith ({}) - 40);
    CHECK (levelWith ({ { "b2.mute", 1 } }) < levelWith ({}) - 40);
}

TEST_CASE ("multiband: cost", "[multiband][.cost]")
{
    for (float bands : { 2.0f, 5.0f })
    {
        auto device = create();
        set (*device, "bands", bands);
        setAll (*device, "lowRatio", 4);
        device->prepare ({});
        WARN (bands + 1 << " bands, lifting too: " << 100 * costOf (*device) << " %; only down: " << 100 * costOf (*preparedWith (create, { { "bands", bands } })) << " %");
    }
}

TEST_CASE ("multiband: muting and solo in the dynamic equalizer never make it louder", "[multiband]")
{
    for (const char* id : { "b1.mute", "b2.mute", "b2.solo", "b3.solo" })
        for (double hz : { 60.0, 700.0, 6000.0 })
        {
            INFO (id << " under " << hz << " Hz");
            auto device = prepared (pinned (create, { { "kind", 2.0f }, { "b1.ratio", 1.0f }, { "b2.ratio", 1.0f }, { "b3.ratio", 1.0f } }));
            for (float value : { 0.0f, 1.0f, 0.0f, 1.0f })
            {
                set (*device, id, value);
                auto audio = sine (hz, 0.3f, 48000, 9600);
                run (*device, audio, 512);
                float peak = 0;
                for (std::size_t n = 0; n < audio.size(); ++n) peak = std::max (peak, std::abs (audio.left[n]));
                CHECK (peak < 0.36f);
            }
        }
}
