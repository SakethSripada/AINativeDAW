#include "SampleTests.h"
#include "dsp/devices/sampler/Sampler.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Type = NoteEvent::Type;

namespace
{
std::unique_ptr<Processor> samplerWith (std::shared_ptr<const SampleMap> map)
{
    auto device = SamplerDevice::create();
    static_cast<SamplerDevice&> (*device).setSamples (std::move (map));
    return device;
}

Factory samplerPlaying (std::shared_ptr<const SampleBuffer> buffer)
{
    return [map = SampleMap::single (std::move (buffer))] { return samplerWith (map); };
}

/** Full level regardless of velocity, with no fade in. */
void makeNeutral (Processor& device)
{
    set (device, "attack", 0.01f);
    set (device, "velocity", 0);
}

std::vector<float> render (Processor& device, std::vector<NoteEvent> events, std::size_t length)
{
    Stereo audio (length);
    run (device, audio, 256, events);
    return audio.left;
}

std::vector<float> tail (const std::vector<float>& x, std::size_t length)
{
    return { x.end() - (long) length, x.end() };
}
}

TEST_CASE ("sampler passes the common checks", "[sampler]")
{
    checkCommon (samplerPlaying (makeSineSample (220, 44100, 1.0)));

    // A looping note with its filter and LFOs on, so that every parameter has something to change.
    const auto sample = makeSineSample (200, 48000, 1.0, 0.25);
    const std::string_view unsteady[] { "transpose", "pitchAmount", "loopMode" };  // pitch moves, or the note runs out
    const Setting settings[] { { "loopMode", 1 }, { "loopEnd", 90 }, { "filterType", 2 }, { "cutoff", 800 }, { "filterAmount", 12 },
                               { "lfo1.target", 2 }, { "lfo1.amount", 30 }, { "lfo2.target", 3 }, { "lfo2.amount", 30 }, { "filterSustain", 50 } };
    checkNoClicks (samplerPlaying (sample), unsteady, settings);
}

TEST_CASE ("the root note is a bit-exact copy that starts on its sample", "[sampler]")
{
    auto sample = noise (0.9f, 20000);
    sample.left.back() = 0;
    auto device = prepared (samplerPlaying (SampleBuffer::create (sample.left, {}, 48000)));
    makeNeutral (*device);

    for (int offset : { 0, 1, 255, 777 })
    {
        device->reset();
        const auto output = render (*device, { { Type::on, offset, 1, 60, 0.5f } }, 24000);
        bool exact = true;

        for (std::size_t i = 0; i < output.size(); ++i)
        {
            const auto position = (long) i - offset;
            exact = exact && output[i] == (position >= 0 && position < 20000 ? sample.left[(std::size_t) position] : 0.0f);
        }

        CHECK (exact);
    }

    set (*device, "reverse", 1);
    set (*device, "attack", 0.01f);
    device->reset();
    const auto output = render (*device, { { Type::on, 10, 1, 60 } }, 24000);
    CHECK (output[10] == 0.0f);
    CHECK (output[11] == sample.left[19998]);
    CHECK (output[5010] == sample.left[14999]);
}

TEST_CASE ("notes play in tune at any sample rate", "[sampler]")
{
    double worst = 0;

    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (float pitch : { 36.0f, 48.0f, 60.0f, 67.5f, 72.0f, 84.0f })
        {
            auto device = prepared (samplerPlaying (makeSineSample (440, 44100, 8.0)), { rate, 512 });
            const auto output = render (*device, { { Type::on, 0, 1, pitch } }, (std::size_t) rate);
            const double expected = 440.0 * std::exp2 ((pitch - 60.0) / 12.0);
            worst = std::max (worst, std::abs (centsBetween (measureHz (tail (output, (std::size_t) (rate / 2)), rate, expected), expected)));
        }

    INFO ("worst error " << worst << " cents");
    CHECK (worst < 0.01);
}

TEST_CASE ("repitched notes keep spurs below -100 dB", "[sampler]")
{
    for (float pitch : { 48.0f, 53.0f, 61.0f, 67.0f, 71.0f })
    {
        auto device = prepared (samplerPlaying (makeSineSample (10000, 44100, 5.0)), { 44100, 512 });
        const auto output = render (*device, { { Type::on, 0, 1, pitch } }, 80000);
        const double expected[] { 10000.0 * std::exp2 ((pitch - 60.0) / 12.0) };
        const double spur = worstSpurDb (tail (output, 65536), 44100, expected);
        INFO ("note " << pitch << ": " << spur << " dB");
        CHECK (spur < -100.0);
    }
}

TEST_CASE ("loops of a sine are seamless in every mode", "[sampler]")
{
    // 100 cycles of 480 Hz, looping over whole cycles in the middle. Ping-pong turns at the peaks.
    const auto sample = makeSample (48000, 10000, [] (double t) { return 0.5 * std::cos (twoPi * 480 * t); });

    struct Case { float mode, crossfade, start, end, pitch; };

    for (auto c : { Case { 1, 0, 20, 50, 60 }, { 1, 0, 20, 50, 65.3f }, { 1, 0, 20, 50, 77 }, { 1, 20, 20, 50, 60 }, { 1, 20, 20, 50, 65.3f },
                    { 1, 20, 20, 50, 77 }, { 2, 0, 20, 50.01f, 60 }, { 2, 0, 20, 50.01f, 65.3f }, { 1, 0, 0, 50, 56.2f }, { 1, 0, 20, 21, 63 } })
    {
        auto device = prepared (samplerPlaying (sample));
        makeNeutral (*device);
        set (*device, "loopMode", c.mode);
        set (*device, "loopCrossfade", c.crossfade);
        set (*device, "loopStart", c.start);
        set (*device, "loopEnd", c.end);
        const auto output = render (*device, { { Type::on, 0, 1, c.pitch } }, 80000);
        const double expected[] { 480.0 * std::exp2 ((c.pitch - 60.0) / 12.0) };
        const double spur = worstSpurDb (tail (output, 65536), 48000, expected);
        INFO ("mode " << c.mode << ", crossfade " << c.crossfade << ", note " << c.pitch << ", end " << c.end << ": " << spur << " dB");
        CHECK (spur < -90.0);
    }
}

TEST_CASE ("a crossfaded loop of unrelated material keeps its level", "[sampler]")
{
    const auto source = noise (0.5f, 96000);
    auto device = prepared (samplerPlaying (SampleBuffer::create (source.left, {}, 48000)));
    makeNeutral (*device);
    set (*device, "loopMode", 1);
    set (*device, "loopStart", 50);
    set (*device, "loopCrossfade", 500);
    const auto output = render (*device, { { Type::on, 0, 1, 60 } }, 240000);
    double low = 1, high = 0;

    for (std::size_t start = 96000; start + 4800 < output.size(); start += 4800)
    {
        double energy = 0;
        for (std::size_t i = 0; i < 4800; ++i)
            energy += output[start + i] * output[start + i];

        low = std::min (low, energy / 4800);
        high = std::max (high, energy / 4800);
    }

    INFO ("level varies by " << 10 * std::log10 (high / low) << " dB");
    CHECK (10 * std::log10 (high / low) < 1.0);
}

TEST_CASE ("a loop until release plays the rest of the sample", "[sampler]")
{
    // A ramp, so the output says which frame is playing.
    const auto sample = makeSample (48000, 48000, [] (double t) { return t * 0.9; });
    auto device = prepared (samplerPlaying (sample));
    makeNeutral (*device);
    set (*device, "loopMode", 3);
    set (*device, "loopStart", 25);
    set (*device, "loopEnd", 50);
    const auto output = render (*device, { { Type::on, 0, 1, 60 }, { Type::off, 96000, 1 } }, 144000);
    CHECK (*std::max_element (output.begin() + 24000, output.begin() + 96000) < 0.46f);
    CHECK (*std::max_element (output.begin() + 96000, output.end()) > 0.85f);
    CHECK (output.back() == 0.0f);
    CHECK (roughness (std::span (output).subspan (95000, 2000)) < 0.001f);
}

TEST_CASE ("a slide bends the sounding note and lands in time", "[sampler]")
{
    for (float curve : { -60.0f, 0.0f, 60.0f })
    {
        auto device = prepared (samplerPlaying (makeSineSample (100, 48000, 12.0)));
        set (*device, "glideCurve", curve);
        const int from = 24000, length = 7213;
        const auto output = render (*device, { { Type::on, 0, 1, 60 }, { Type::slide, from, 1, 67, 0.8f, 0, (float) length / 48000.0f } }, 96000);
        const double target = 100.0 * std::exp2 (7.0 / 12.0);

        // From the landing sample on, the wave is a steady sine. Fit its phase late and look back.
        const std::span after (output.data() + from + length, 48000);
        const double cents = centsBetween (measureHz (after.first (4096), 48000, target), target);
        INFO ("right after landing: " << cents << " cents");
        CHECK (std::abs (cents) < 0.5);
        CHECK (roughness (std::span (output).subspan (20000)) <= roughness (after) * 1.001f);

        const std::span before (output.data() + from - 4096, 4096);
        CHECK (std::abs (centsBetween (measureHz (before, 48000, 100), 100)) < 0.5);

        // Just before landing it has not arrived yet, which a snap at the end would show.
        const double late = measureHz (std::span (output.data() + from + length - 960, 960), 48000, target);
        CHECK (late < target * 0.9995);
    }
}

TEST_CASE ("legato bends and returns, mono restarts", "[sampler]")
{
    const std::vector<NoteEvent> overlapping { { Type::on, 0, 1, 60 }, { Type::on, 24000, 2, 67 }, { Type::off, 72000, 2 }, { Type::off, 120000, 1 } };
    const auto sample = makeSineSample (200, 48000, 8.0);
    const double fifth = 200 * std::exp2 (7.0 / 12.0);

    auto device = prepared (samplerPlaying (sample));
    makeNeutral (*device);
    set (*device, "voiceMode", 2);
    set (*device, "mode", 1);
    auto output = render (*device, overlapping, 144000);
    CHECK (std::abs (centsBetween (measureHz (std::span (output).subspan (40000, 20000), 48000, fifth), fifth)) < 0.1);
    CHECK (std::abs (centsBetween (measureHz (std::span (output).subspan (90000, 20000), 48000, 200), 200)) < 0.1);
    CHECK (output.back() == 0.0f);
    CHECK (roughness (std::span (output).subspan (100, 119000)) < roughness (std::span (output).subspan (40000, 20000)) * 1.001f);

    // Mono: the second note starts the sample again, so it equals a note played on its own.
    set (*device, "voiceMode", 1);
    set (*device, "glideMode", 0);
    device->reset();
    output = render (*device, overlapping, 70000);
    device->reset();
    const auto alone = render (*device, { { Type::on, 24000, 2, 67 } }, 70000);
    CHECK (std::equal (output.begin() + 24200, output.end(), alone.begin() + 24200));

    // Always gliding works for separate notes as well.
    set (*device, "glideMode", 2);
    device->reset();
    output = render (*device, { { Type::on, 0, 1, 60 }, { Type::off, 10000, 1 }, { Type::on, 24000, 2, 67 } }, 70000);
    CHECK (measureHz (std::span (output).subspan (24000, 960), 48000, 200) < fifth * 0.93);
    CHECK (std::abs (centsBetween (measureHz (std::span (output).subspan (40000, 20000), 48000, fifth), fifth)) < 0.1);
}

TEST_CASE ("choking, stealing and swapping samples don't click", "[sampler]")
{
    const auto tone = makeSineSample (110, 48000, 4.0);
    auto map = std::make_shared<SampleMap>();
    map->zones.push_back ({ .buffer = tone, .highKey = 59, .root = 48.0f, .chokeGroup = 1 });
    map->zones.push_back ({ .buffer = tone, .lowKey = 60, .root = 60.0f, .chokeGroup = 1 });

    auto device = prepared ([&] { return samplerWith (map); });
    set (*device, "attack", 5);
    set (*device, "velocity", 0);
    Stereo audio (48000);
    const std::vector<NoteEvent> events { { Type::on, 0, 1, 48 }, { Type::on, 24111, 2, 60 } };
    run (*device, audio, 256, events);
    const std::span x (audio.left);

    // A 3 ms fade bends the wave a little; a cut of this tone would score 0.5.
    INFO ("choke " << roughness (x.subspan (20000)) << ", steady " << roughness (x.subspan (30000)));
    CHECK (roughness (x.subspan (20000, 28000)) < 0.002f);

    // Only one voice is left after the fade.
    const float peak = *std::max_element (x.begin() + 24111 + 400, x.end());
    CHECK (peak < 0.505f);
    CHECK (peak > 0.49f);

    // Hundreds of steals in a row, with a polyphony of four.
    device = prepared (samplerPlaying (tone));
    set (*device, "voices", 4);
    set (*device, "attack", 5);
    std::vector<NoteEvent> many;

    for (int i = 0; i < 300; ++i)
        many.push_back ({ Type::on, 100 + i * 150, i, 60.0f + (float) (i % 5), 0.5f });

    const auto output = render (*device, many, 48000);
    INFO ("stealing " << roughness (output));
    CHECK (roughness (output) < 0.004f);

    // A new sample leaves the sounding note alone.
    device = prepared (samplerPlaying (tone));
    const auto undisturbed = render (*device, { { Type::on, 0, 1, 60 } }, 24000);
    device = prepared (samplerPlaying (tone));
    auto first = render (*device, { { Type::on, 0, 1, 60 } }, 12032);
    auto& sampler = static_cast<SamplerDevice&> (*device);
    sampler.setSamples (SampleMap::single (makeSineSample (500, 48000, 1.0)));
    const auto rest = render (*device, {}, 11968);
    first.insert (first.end(), rest.begin(), rest.end());
    CHECK (first == undisturbed);
}

TEST_CASE ("cut points inside a sample are faded, natural ends are not", "[sampler]")
{
    auto device = prepared (samplerPlaying (makeSineSample (110, 48000, 2.0)));
    set (*device, "attack", 2);
    set (*device, "start", 10.13f);
    set (*device, "end", 40.17f);
    const auto output = render (*device, { { Type::on, 0, 1, 60 } }, 48000);
    CHECK (roughness (output) < 0.003f);
}

TEST_CASE ("zones follow key, velocity and round robin", "[sampler]")
{
    const auto constant = [] (double value) { return makeSample (48000, 4800, [=] (double) { return value; }); };
    auto map = std::make_shared<SampleMap>();
    map->zones.push_back ({ .buffer = constant (0.1), .highKey = 40, .highVelocity = 0.5f });
    map->zones.push_back ({ .buffer = constant (0.2), .highKey = 40, .lowVelocity = 0.51f });
    map->zones.push_back ({ .buffer = constant (0.3), .lowKey = 41, .roundRobinPosition = 0, .roundRobinLength = 2 });
    map->zones.push_back ({ .buffer = constant (0.4), .lowKey = 41, .roundRobinPosition = 1, .roundRobinLength = 2 });

    auto device = prepared ([&] { return samplerWith (map); });
    makeNeutral (*device);
    set (*device, "mode", 1);

    const auto valueOf = [&] (float pitch, float velocity)
    {
        return render (*device, { { Type::on, 0, 1, pitch, velocity }, { Type::off, 1000, 1 } }, 9600)[500];
    };

    CHECK (std::abs (valueOf (36, 0.3f) - 0.1f) < 1.0e-5f);
    CHECK (std::abs (valueOf (36, 0.9f) - 0.2f) < 1.0e-5f);
    CHECK (std::abs (valueOf (60, 0.9f) - 0.3f) < 1.0e-5f);
    CHECK (std::abs (valueOf (60, 0.9f) - 0.4f) < 1.0e-5f);
    CHECK (std::abs (valueOf (60, 0.9f) - 0.3f) < 1.0e-5f);
}

TEST_CASE ("play modes treat note ends differently", "[sampler]")
{
    const auto sample = makeSineSample (300, 48000, 1.0);
    const std::vector<NoteEvent> tap { { Type::on, 0, 1, 60 }, { Type::off, 4800, 1 } };
    auto device = prepared (samplerPlaying (sample));
    const auto soundsAt = [] (const std::vector<float>& x, std::size_t i) { return roughness (std::span (x).subspan (i, 1000)) > 1.0e-4f; };

    CHECK (soundsAt (render (*device, tap, 48000), 30000));

    set (*device, "mode", 1);
    device->reset();
    CHECK (! soundsAt (render (*device, tap, 48000), 30000));

    set (*device, "mode", 2);
    device->reset();
    CHECK (soundsAt (render (*device, tap, 48000), 30000));
    device->reset();
    CHECK (! soundsAt (render (*device, { { Type::on, 0, 1, 60 }, { Type::off, 4800, 1 }, { Type::on, 9600, 2, 60 } }, 48000), 30000));

    // A one-shot that loops still has to stop when its key goes up.
    set (*device, "mode", 0);
    set (*device, "loopMode", 1);
    device->reset();
    CHECK (! soundsAt (render (*device, tap, 48000), 30000));
}

TEST_CASE ("pitch and filter envelopes reach their amounts", "[sampler]")
{
    auto device = prepared (samplerPlaying (makeSineSample (200, 48000, 4.0)));
    set (*device, "pitchAmount", 24);
    set (*device, "pitchDecay", 200);
    const auto output = render (*device, { { Type::on, 0, 1, 60 } }, 96000);
    CHECK (measureHz (std::span (output).first (480), 48000, 700) > 600);
    CHECK (std::abs (centsBetween (measureHz (std::span (output).subspan (24000, 40000), 48000, 200), 200)) < 0.01);

    // A closed low-pass that the envelope opens.
    device = prepared (samplerPlaying (makeSineSample (1000, 48000, 4.0)));
    set (*device, "filterType", 2);
    set (*device, "cutoff", 100);
    set (*device, "filterAmount", 72);
    set (*device, "filterDecay", 500);
    const auto swept = render (*device, { { Type::on, 0, 1, 60 } }, 96000);
    CHECK (levelAt ({ swept.begin() + 100, swept.begin() + 1540 }, 1000, 48000) > -16.0);
    CHECK (levelAt ({ swept.begin() + 48000, swept.end() }, 1000, 48000) < -80.0);
}
