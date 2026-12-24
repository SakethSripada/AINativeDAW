#include "EffectMeasurements.h"
#include "ReverbAnalysis.h"
#include "dsp/core/Math.h"
#include "dsp/devices/convolution/ConvolutionDevice.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <thread>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
constexpr int drumRoom = 4, concertHall = 7, brightPlate = 11, telephone = 17;

/** A file system of a few files with one click in each channel, at 10, 20, 30 and 40 samples. */
ImpulseAudio readTestFile (const std::string& path, std::string& error)
{
    ImpulseAudio audio;
    const auto channels = path == "true.wav" ? 4u : path == "stereo.wav" ? 2u : path == "mono.wav" ? 1u : path == "three.wav" ? 3u : 0u;
    if (channels == 0) error = "there is no such file";
    for (std::size_t c = 0; c < channels; ++c)
    {
        audio.channels.emplace_back (4000);
        audio.channels.back()[10 * (c + 1)] = 1;
    }
    return audio;
}

std::unique_ptr<Processor> makeWithFiles()      { return std::make_unique<ConvolutionDevice> (readTestFile); }

/** Only the space, whole. Offline, as then every change is heard at once. */
std::unique_ptr<Processor> wet (std::vector<Preset> settings, double sampleRate = 48000, const Factory& create = ConvolutionDevice::create)
{
    settings.insert (settings.begin(), { { "mix", 100 }, { "lowCut", 20 }, { "width", 100 / 0.9f } });
    return prepared (withDefaults (create, std::move (settings)), { sampleRate, 512, true });
}

Stereo responseTo (Processor& device, float left, float right, double seconds, double sampleRate = 48000)
{
    device.reset();
    Stereo audio ((std::size_t) (seconds * sampleRate));
    audio.left[0] = left;
    audio.right[0] = right;
    run (device, audio, 512);
    return audio;
}

Stereo pinkNoise (std::size_t length)
{
    auto audio = noise (0.5f, length, 3);
    for (auto* side : { &audio.left, &audio.right })
    {
        double a = 0, b = 0, c = 0;
        for (auto& x : *side)
        {
            a = 0.99765 * a + x * 0.0990460;
            b = 0.96300 * b + x * 0.2965164;
            c = 0.57000 * c + x * 1.0526913;
            x = 0.1f * (float) (a + b + c + x * 0.1848);
        }
    }
    return audio;
}

double decibelsOf (std::span<const float> x)    { return 20 * std::log10 (rms (x)); }
}

TEST_CASE ("the convolution reverb passes the common checks", "[dsp][convolution]")
{
    checkCommon (ConvolutionDevice::create);
    checkCommon (withDefaults (ConvolutionDevice::create, { { "space", telephone }, { "modulationDepth", 80 }, { "lowGain", 6 }, { "duck", 12 }, { "predelay", 20 } }));
}

TEST_CASE ("nothing about the convolution reverb clicks", "[dsp][convolution]")
{
    checkNoClicks (ConvolutionDevice::create, {}, std::array { Setting { "mix", 100 }, Setting { "modulationDepth", 30 } });
}

TEST_CASE ("the space is heard at once and nothing is reported as latency", "[dsp][convolution]")
{
    auto device = wet ({ { "space", telephone } });
    CHECK (device->latencySamples() == 0);
    const auto response = responseTo (*device, 0.5f, 0.5f, 0.1);
    CHECK (std::abs (response.left[0]) + std::abs (response.left[1]) + std::abs (response.left[2]) > 0.01f);
}

TEST_CASE ("impulse files play in mono, stereo and true stereo", "[dsp][convolution]")
{
    const auto play = [] (std::string_view file, float left, float right)
    {
        auto device = wet ({}, 48000, makeWithFiles);
        setText (*device, "file", file);
        return responseTo (*device, left, right, 0.1);
    };

    for (auto [file, leftAt, rightAt] : { std::tuple { "mono.wav", 10u, 10u }, { "stereo.wav", 10u, 20u } })
    {
        INFO (file);
        const auto left = play (file, 1, 0), right = play (file, 0, 1);
        CHECK (left.left[leftAt] > 0.5f);
        CHECK (rms (left.right) < 1.0e-5);
        CHECK (right.right[rightAt] > 0.5f);
        CHECK (rms (right.left) < 1.0e-5);
    }

    const auto left = play ("true.wav", 1, 0), right = play ("true.wav", 0, 1);
    CHECK (left.left[10] > 0.4f);
    CHECK (left.right[20] > 0.4f);
    CHECK (right.left[30] > 0.4f);
    CHECK (right.right[40] > 0.4f);

    auto device = wet ({ { "trueStereo", 0 } }, 48000, makeWithFiles);
    setText (*device, "file", "true.wav");
    const auto apart = responseTo (*device, 1, 0, 0.1);
    CHECK (apart.left[10] > 0.5f);
    CHECK (rms (apart.right) < 1.0e-5);
}

TEST_CASE ("a file that can't be used says why and an empty name goes back to the space", "[dsp][convolution]")
{
    const auto device = makeWithFiles();
    CHECK (device->prepareData (0, "missing.wav").error == "there is no such file");
    CHECK (device->prepareData (0, "three.wav").error == "it has to have one, two or four channels");
    CHECK (ConvolutionDevice().prepareData (0, "mono.wav").data == nullptr);
    CHECK (device->prepareData (0, "").data != nullptr);

    std::string error;
    CHECK (impulseFromAudio ({ { std::vector<float> (100) }, 48000 }, error) == nullptr);
    CHECK (error == "it is silent");
    CHECK (impulseFromAudio ({ { { 0.5f, std::numeric_limits<float>::quiet_NaN() } }, 48000 }, error) == nullptr);
    CHECK (error == "it is damaged");
}

TEST_CASE ("every space is as loud as the sound that goes in", "[dsp][convolution]")
{
    const auto input = pinkNoise (48000 * 6);
    const double before = decibelsOf (std::span (input.left).last (96000));

    for (std::size_t space = 0; space < SpaceLibrary::names.size(); ++space)
    {
        auto audio = input;
        run (*wet ({ { "space", (float) space } }), audio, 512);
        const double after = 0.5 * (decibelsOf (std::span (audio.left).last (96000)) + decibelsOf (std::span (audio.right).last (96000)));
        INFO (SpaceLibrary::names[space] << ": " << after - before << " dB");
        CHECK (std::abs (after - before) < 2.0);
    }
}

TEST_CASE ("every space is finite at the extremes of its settings and at every rate", "[dsp][convolution]")
{
    for (std::size_t space = 0; space < SpaceLibrary::names.size(); ++space)
    {
        const auto impulse = SpaceLibrary::shared().space ((int) space);
        ImpulseShaper shaper;

        for (const auto& path : impulse->paths)
            CHECK (std::ranges::all_of (path, [] (float x) { return std::isfinite (x); }));

        for (const ImpulseShape shape : { ImpulseShape {}, ImpulseShape { 0.5, 0.1, 0.25, 0.25 }, ImpulseShape { 2, 2, 2, 2 } })
            for (double rate : { 44100.0, 192000.0 })
            {
                INFO (SpaceLibrary::names[space] << " at " << rate << ", size " << shape.size);
                const auto outline = shaper.shape (impulse, shape, rate).outline;
                CHECK (std::isfinite (outline->seconds));
                for (auto& side : outline->levels) CHECK (std::ranges::all_of (side, [] (float x) { return std::isfinite (x); }));
            }
    }
}

TEST_CASE ("a single click leaves the sound at its level", "[dsp][convolution]")
{
    auto device = wet ({}, 48000, makeWithFiles);
    setText (*device, "file", "mono.wav");
    CHECK (responseTo (*device, 0.5f, 0.5f, 0.1).left[10] == Approx (0.5f).epsilon (0.02));
}

TEST_CASE ("the spaces survive mono and lean to neither side", "[dsp][convolution]")
{
    for (std::size_t space = 0; space < SpaceLibrary::names.size(); ++space)
    {
        const auto response = responseTo (*wet ({ { "space", (float) space }, { "width", 100 } }), 0.5f, 0.5f, 3);
        std::vector<float> mono (response.size());
        for (std::size_t i = 0; i < mono.size(); ++i) mono[i] = 0.5f * (response.left[i] + response.right[i]);
        const double left = decibelsOf (response.left), right = decibelsOf (response.right);
        INFO (SpaceLibrary::names[space] << ": left " << left << ", right " << right << ", mono " << decibelsOf (mono));
        CHECK (std::abs (left - right) < 2.0);
        CHECK (decibelsOf (mono) - 0.5 * (left + right) > -3.6);
    }
}

TEST_CASE ("the decay of a room follows its settings", "[dsp][convolution]")
{
    const auto time = [] (std::vector<Preset> settings, double hz)
    {
        settings.push_back ({ "space", drumRoom });
        const auto response = responseTo (*wet (settings), 1, 0, 3);
        return reverbTime (response.left, hz, 48000);
    };

    const double middle = time ({}, 1000), low = time ({}, 100), high = time ({}, 8000);
    CHECK (middle == Approx (1.25).epsilon (0.15));
    CHECK (time ({ { "decay", 50 } }, 1000) == Approx (middle * 0.5).epsilon (0.12));
    CHECK (time ({ { "decay", 160 } }, 1000) == Approx (middle * 1.6).epsilon (0.12));
    CHECK (time ({ { "lowDecay", 0.5f } }, 100) == Approx (low * 0.5).epsilon (0.2));
    CHECK (time ({ { "lowDecay", 0.5f } }, 1000) == Approx (middle).epsilon (0.1));
    CHECK (time ({ { "highDecay", 0.5f } }, 8000) == Approx (high * 0.5).epsilon (0.15));
    CHECK (time ({ { "size", 200 } }, 500) == Approx (middle * 2).epsilon (0.15));
}

TEST_CASE ("a longer decay never makes a response swell", "[dsp][convolution]")
{
    const auto check = [] (const ImpulsePtr& impulse, std::string_view name)
    {
        ImpulseShaper shaper;
        for (const ImpulseShape shape : { ImpulseShape { 1, 2, 1, 1 }, ImpulseShape { 1, 2, 2, 2 }, ImpulseShape { 2, 2, 2, 2 }, ImpulseShape { 0.5, 1.2, 1, 2 } })
        {
            const auto before = shaper.shape (impulse, { shape.size }, 48000).outline, after = shaper.shape (impulse, shape, 48000).outline;
            const auto latest = [] (const ImpulseOutline& o)
            {
                float early = -200, late = -200;
                for (auto& side : o.levels) for (std::size_t i = 0; i < side.size(); ++i) (i < side.size() / 3 ? early : late) = std::max (i < side.size() / 3 ? early : late, side[i]);
                return late - early;
            };
            INFO (name << ", decay " << shape.decay << ", highs " << shape.highDecay << ", size " << shape.size << ": " << latest (*after) << " dB, " << latest (*before) << " before");
            CHECK (std::isfinite (latest (*after)));
            CHECK (after->seconds > 0.004);
            CHECK (latest (*after) < std::max (0.0f, latest (*before)) + 3);
        }
    };

    for (std::size_t i = 0; i < SpaceLibrary::names.size(); ++i) check (SpaceLibrary::shared().space ((int) i), SpaceLibrary::names[i]);

    // A loud click in front of a quiet room, as a microphone close to the speaker records it.
    for (float level : { 0.0005f, 0.005f })
    {
        ImpulseAudio audio { { noise (level, 120000).left } };
        for (std::size_t i = 0; i < 120000; ++i) audio.channels[0][i] *= (float) std::pow (10.0, -3 * (double) i / 120000);
        audio.channels[0][0] = 1;
        std::string error;
        check (impulseFromAudio (audio, error), "a close click");
    }
}

TEST_CASE ("a response for a million taps is the same in larger partitions", "[dsp][convolution]")
{
    const auto left = noise (0.01f, 60000).left;
    const std::array<std::span<const float>, 4> paths { left, left, {}, {} };
    auto one = noise (0.3f, 96000), other = one;

    for (auto [audio, longest] : { std::pair { &one, 60000 }, { &other, 1000000 } })
    {
        StagedConvolver convolver;
        convolver.prepare (longest);
        convolver.setKernel (std::make_shared<ConvolutionKernel> (paths, longest));
        convolver.reset();
        for (std::size_t i = 0; i < audio->size(); i += 480) convolver.process (audio->left.data() + i, audio->right.data() + i, 480);
    }
    CHECK (differenceDb (one, other) < -90);
}

TEST_CASE ("a space that keeps changing leaves time for the others", "[dsp][convolution]")
{
    auto busy = prepared (withDefaults (ConvolutionDevice::create, { { "space", concertHall } }));
    ConvolutionDevice other;
    other.prepare ({ 48000, 512 });
    const auto before = other.outline();
    set (other, "space", telephone);

    for (int i = 0; i < 400 && other.outline() == before; ++i)
    {
        set (*busy, "size", 60.0f + (float) (i % 100));
        std::this_thread::sleep_for (std::chrono::milliseconds (10));
    }
    CHECK (other.outline() != before);
}

TEST_CASE ("size, attack, length and reverse shape the response", "[dsp][convolution]")
{
    const auto levelIn = [] (const Stereo& s, double from, double to) { return decibelsOf (std::span (s.left).subspan ((std::size_t) (from * 48000), (std::size_t) ((to - from) * 48000))); };
    const auto play = [] (std::vector<Preset> settings)
    {
        settings.push_back ({ "space", drumRoom });
        return responseTo (*wet (settings), 1, 1, 3);
    };

    const auto plain = play ({});
    CHECK (levelIn (plain, 0, 0.1) > levelIn (plain, 0.4, 0.5) + 12);

    const auto swelling = play ({ { "attack", 400 } });
    CHECK (levelIn (swelling, 0.25, 0.35) > levelIn (swelling, 0, 0.1) + 6);

    const auto gated = play ({ { "length", 15 } });
    CHECK (levelIn (gated, 0.35, 1) < -150);
    CHECK (levelIn (gated, 0.1, 0.2) > -60);

    const auto backward = play ({ { "reverse", 1 }, { "length", 50 } });
    CHECK (levelIn (backward, 0.6, 0.7) > levelIn (backward, 0.1, 0.2) + 12);
    CHECK (levelIn (backward, 1.2, 2) < -150);
}

TEST_CASE ("a response sounds the same at every sample rate", "[dsp][convolution]")
{
    const auto reference = responseTo (*wet ({ { "space", brightPlate } }), 1, 1, 2);
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        INFO (rate);
        const auto other = responseTo (*wet ({ { "space", brightPlate } }, rate), 1, 1, 2, rate);
        for (double hz : { 500.0, 2000.0, 8000.0 })
            CHECK (reverbTime (other.left, hz, rate) == Approx (reverbTime (reference.left, hz, 48000)).epsilon (0.05));
        CHECK (rms (other.left) * rate == Approx (rms (reference.left) * 48000).epsilon (0.08));
    }
}

TEST_CASE ("another space takes over without a gap while the old one rings on", "[dsp][convolution]")
{
    auto device = prepared (withDefaults (ConvolutionDevice::create, { { "mix", 100 }, { "space", concertHall } }));
    auto audio = sine (300, 0.3f, 48000, 96000);
    run (*device, audio, 512);
    set (*device, "space", drumRoom);

    double quietest = 0;
    for (int i = 0; i < 100; ++i)
    {
        auto more = sine (300, 0.3f, 48000, 4800);
        run (*device, more, 512);
        quietest = std::min (quietest, decibelsOf (more.left));
        std::this_thread::sleep_for (std::chrono::milliseconds (5));
    }
    CHECK (quietest > decibelsOf (std::span (audio.left).last (24000)) - 15);
}

TEST_CASE ("an export of a moving size is the same every time and for every block", "[dsp][convolution]")
{
    const auto play = [] (int blockSize)
    {
        auto device = wet ({ { "space", telephone } });
        auto audio = noise (0.25f, 48000);
        for (std::size_t start = 0; start < audio.size(); start += 9600)
        {
            Stereo part (9600);
            std::copy_n (audio.left.begin() + (std::ptrdiff_t) start, 9600, part.left.begin());
            std::copy_n (audio.right.begin() + (std::ptrdiff_t) start, 9600, part.right.begin());
            set (*device, "size", 60.0f + 20.0f * (float) (start / 9600));
            run (*device, part, blockSize);
            std::copy (part.left.begin(), part.left.end(), audio.left.begin() + (std::ptrdiff_t) start);
            std::copy (part.right.begin(), part.right.end(), audio.right.begin() + (std::ptrdiff_t) start);
        }
        return audio;
    };

    const auto once = play (480), again = play (480), finer = play (32);
    CHECK (once.left == again.left);
    CHECK (differenceDb (once, finer) < -110);
}

TEST_CASE ("drift moves the tail and keeps its loudness", "[dsp][convolution]")
{
    auto still = pinkNoise (96000), moving = still;
    run (*wet ({ { "space", drumRoom } }), still, 512);
    run (*wet ({ { "space", drumRoom }, { "modulationDepth", 100 }, { "modulationRate", 1 } }), moving, 512);
    CHECK (differenceDb (still, moving) > -30);
    CHECK (decibelsOf (moving.left) == Approx (decibelsOf (still.left)).margin (0.5));
}

TEST_CASE ("the longest space takes a small part of a core", "[dsp][convolution]")
{
    const double cost = cpuPercent (*prepared (withDefaults (ConvolutionDevice::create, { { "space", 9 } })));
    INFO (cost << " %");
    CHECK (cost < 6);

    // At 192 kHz there is four times the sound for a response that is four times as long.
    auto fast = prepared (withDefaults (ConvolutionDevice::create, { { "space", 9 } }), { 192000, 512 });
    auto audio = noise (0.2f, 192000);
    const auto start = std::chrono::steady_clock::now();
    run (*fast, audio, 512);
    const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    INFO (seconds * 100 << " % at 192 kHz");
    CHECK (seconds < 0.8);                      // about 0.3 when nothing else runs
}
