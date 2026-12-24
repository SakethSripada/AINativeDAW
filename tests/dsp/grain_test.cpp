#include "DeviceTests.h"
#include "Spectrum.h"
#include "dsp/grain/GrainCloud.h"
#include "dsp/grain/PitchShifter.h"
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace daw::dsp;
using namespace daw::dsp::test;
using Catch::Approx;

namespace
{
constexpr double rate = 48000;
using LiveCloud = GrainCloud<LiveRecording>;

/** Plays live grains of the input from `delay` samples ago. */
Stereo granulate (const Stereo& input, LiveCloud::Settings settings, double delay, std::size_t blockSize = 256, std::uint64_t seed = 5)
{
    LiveRecording recording;
    recording.prepare (3 * 48000, (int) blockSize);
    LiveCloud cloud;
    cloud.prepare (rate, 256);
    cloud.reset (seed);
    settings.growth = 1;
    Stereo output (input.size());

    for (std::size_t start = 0; start < input.size(); start += blockSize)
    {
        const auto n = std::min (blockSize, input.size() - start);
        settings.position = (double) recording.written() - delay;
        recording.write (input.left.data() + start, input.right.data() + start, (int) n);
        cloud.process (recording, settings, output.left.data() + start, output.right.data() + start, (int) n);
    }

    return output;
}

double levelDb (const std::vector<float>& audio, std::size_t from = 0)
{
    double sum = 0;
    for (auto i = from; i < audio.size(); ++i)
        sum += (double) audio[i] * audio[i];
    return 10.0 * std::log10 (sum / (double) (audio.size() - from) + 1.0e-20);
}
}

TEST_CASE ("regular grains without a shift are a plain delay", "[dsp][grain]")
{
    const auto input = noise (0.5f, 96000);

    for (const double density : { 25.0, 50.0, 100.0 })
    {
        LiveCloud::Settings s;
        s.grainsPerSecond = density;                            // 2, 4 and 8 at a time
        s.lengthSeconds = 0.08;
        const auto output = granulate (input, s, 1000);
        double worst = 0;

        for (std::size_t i = 10000; i < input.size(); ++i)
            worst = std::max (worst, (double) std::abs (output.left[i] - input.left[i - 1000]));

        INFO (density << " grains a second");
        CHECK (worst < 0.0005);                                 // 60 dB below the input
    }
}

TEST_CASE ("scattered grains keep their level at any density", "[dsp][grain]")
{
    const auto input = sine (400, 0.5f, rate, 12 * 48000);
    const double original = levelDb (input.left);

    for (const double density : { 40.0, 100.0, 400.0, 1500.0 })
    {
        LiveCloud::Settings s;
        s.grainsPerSecond = density;
        s.irregularity = 0.3f;
        s.spraySeconds = 0.5;
        s.lengthSeconds = 0.1;
        const auto output = granulate (input, s, 1000);
        INFO (density << " grains a second");
        CHECK (levelDb (output.left, 48000) == Approx (original).margin (1));
    }
}

TEST_CASE ("grains repeat with their seed and in any block size", "[dsp][grain]")
{
    const auto input = noise (0.5f, 48000);
    LiveCloud::Settings s;
    s.grainsPerSecond = 90;
    s.irregularity = 1;
    s.spraySeconds = 0.2;
    s.pitchSpread = 12;
    s.reverseShare = 0.5f;
    s.width = 1;
    s.window = GrainWindow::make (0.5f, -0.5f);
    const auto once = granulate (input, s, 5000);
    CHECK (levelDb (once.left) > -30);
    CHECK (differenceDb (once, granulate (input, s, 5000, 256)) <= -200);
    CHECK (differenceDb (once, granulate (input, s, 5000, 64)) < -100);
    CHECK (differenceDb (once, granulate (input, s, 5000, 1000)) < -100);
    CHECK (differenceDb (once, granulate (input, s, 5000, 256, 6)) > -30);
}

TEST_CASE ("grains are transposed, by scale if wanted", "[dsp][grain]")
{
    const auto input = sine (500, 0.5f, rate, 4 * 48000);
    LiveCloud::Settings s;
    s.grainsPerSecond = 0.1;
    s.lengthSeconds = 3.9;
    s.pitch = 7;
    s.window = GrainWindow::make (1, 0);
    const Spectrum fifth (granulate (input, s, 100).left, rate, 48000);
    CHECK (fifth.levelDb (500 * std::exp2 (7.0 / 12)) == Approx (-6.02).margin (0.05));
    CHECK (fifth.levelDb (500) < -90);

    // Spread over an octave each way, only the notes of the scale come out.
    s.grainsPerSecond = 20;
    s.lengthSeconds = 0.5;
    s.pitch = 0;
    s.pitchSpread = 12;
    s.scale = findScale ("majorPentatonic");
    const Spectrum chord (granulate (input, s, 100).left, rate, 48000);
    const auto note = [&] (int semitones) { return chord.levelDb (500 * std::exp2 (semitones / 12.0)); };

    for (int inside : { -8, -5, 2, 4, 7, 9 })
        for (int outside : { -7, -6, 1, 3, 5, 6, 8 })
            CHECK (note (inside) > note (outside) + 10);
}

TEST_CASE ("live grains never read what hasn't been played", "[dsp][grain]")
{
    // An impulse can't be heard before it happens, however fast or slow the grains are.
    Stereo input (96000);
    input.left[48000] = input.right[48000] = 1;

    for (const float pitch : { -24.0f, 0.0f, 24.0f })
        for (const float reverse : { 0.0f, 1.0f })
        {
            LiveCloud::Settings s;
            s.grainsPerSecond = 200;
            s.lengthSeconds = 0.1;
            s.pitch = pitch;
            s.reverseShare = reverse;
            const auto output = granulate (input, s, 0);
            const auto first = std::find_if (output.left.begin(), output.left.end(), [] (float x) { return x != 0.0f; });
            INFO ("pitch " << pitch << " reverse " << reverse);
            CHECK (first != output.left.end());
            CHECK (first - output.left.begin() >= 48000);
        }
}

TEST_CASE ("a frozen recording and a sample can be held and scanned", "[dsp][grain]")
{
    const auto tone = sine (300, 0.5f, rate, 48000);
    LiveRecording recording;
    recording.prepare (48000, 512);
    recording.write (tone.left.data(), tone.right.data(), 48000);
    LiveCloud cloud;
    cloud.prepare (rate, 64);
    LiveCloud::Settings s;
    s.position = 24000;
    s.advance = 0;
    s.spraySeconds = 0.1;
    s.grainsPerSecond = 100;
    Stereo held (5 * 48000);

    for (std::size_t i = 0; i < held.size(); i += 512)
        cloud.process (recording, s, held.left.data() + i, held.right.data() + i, (int) std::min (held.size() - i, (std::size_t) 512));

    CHECK (levelDb (held.left, 48000) == Approx (levelDb (tone.left)).margin (1.5));

    // Regular grains that move on at the original speed give the sample back.
    const auto sample = SampleBuffer::create (tone.left, tone.right, rate);
    const RecordedSample source (*sample);
    GrainCloud<RecordedSample> player;
    player.prepare (rate, 64);
    GrainCloud<RecordedSample>::Settings t;
    Stereo played (40000);

    for (std::size_t i = 0; i < played.size(); i += 500)
    {
        t.position = (double) i;
        player.process (source, t, played.left.data() + i, played.right.data() + i, 500);
    }

    double worst = 0;
    for (std::size_t i = 4000; i < played.size(); ++i)
        worst = std::max (worst, (double) std::abs (played.left[i] - tone.left[i]));
    CHECK (worst < 0.0005);
}

TEST_CASE ("the pitch shifter shifts notes cleanly", "[dsp][grain]")
{
    for (const float semitones : { -24.0f, -12.0f, -5.0f, 0.3f, 7.0f, 12.0f, 24.0f })
        for (const double hz : { 110.0, 440.0, 2000.0 })
        {
            PitchShifter shifter;
            shifter.prepare (rate);
            shifter.setSemitones (semitones);
            shifter.reset();
            const auto input = sine (hz, 0.5f, rate, 4 * 48000);
            std::vector<float> output;

            for (std::size_t i = 0; i < input.size(); ++i)
                output.push_back (shifter.process (input.left[i], input.right[i]).left);

            const Spectrum spectrum (output, rate, 48000);
            const double wanted = hz * std::exp2 (semitones / 12.0), level = spectrum.levelDb (wanted);
            INFO (hz << " Hz by " << semitones);
            CHECK (level == Approx (-6.02).margin (0.5));

            // Everything the grains add around the note.
            CHECK (spectrum.worstSpurDb (wanted, 20, std::min (20000.0, 6 * wanted)) < level - 35);
        }
}

TEST_CASE ("the pitch shifter keeps the level of noise and delays little at rest", "[dsp][grain]")
{
    const auto input = noise (0.5f, 4 * 48000);
    PitchShifter shifter;
    shifter.prepare (rate);
    double difference = 0;

    for (std::size_t i = 0; i < 48000; ++i)
        difference = std::max (difference, (double) std::abs (shifter.process (input.left[i], input.right[i]).left - (i < 12 ? 0.0f : input.left[i - 12])));

    CHECK (difference < 1.0e-6);
    shifter.setSemitones (-7);
    std::vector<float> output;

    for (std::size_t i = 48000; i < input.size(); ++i)
        output.push_back (shifter.process (input.left[i], input.right[i]).left);

    CHECK (levelDb (output, 48000) == Approx (levelDb (input.left)).margin (0.5));
}

TEST_CASE ("changing the shift doesn't click", "[dsp][grain]")
{
    const auto input = sine (200, 0.5f, rate, 4 * 48000);
    PitchShifter shifter;
    shifter.prepare (rate);
    double worst = 0, last = 0, before = 0;

    for (std::size_t i = 0; i < input.size(); ++i)
    {
        if (i % 7001 == 7000)
            shifter.setSemitones (i % 14002 == 7000 ? 12.0f : -12.0f);

        const double x = shifter.process (input.left[i], input.right[i]).left;

        if (i > 20)
            worst = std::max (worst, std::abs (x - 2.0 * last + before));

        before = last;
        last = x;
    }

    // Of a tone at 400 Hz it's 0.0014, and of a step as large as the tone 0.5.
    CHECK (worst < 0.003);
}
