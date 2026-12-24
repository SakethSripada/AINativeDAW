#include "commands/SessionFixture.h"
#include <catch2/generators/catch_generators.hpp>

using namespace daw;

namespace
{
/** A file with a click on every second. At 60 bpm that is every beat, so the clicks have to
    stay on the song's beats at any tempo. */
struct Fixture : test::SessionFixture
{
    juce::TemporaryFile file { ".wav" };

    void addClicks (double seconds, int fileRate = 44100)
    {
        juce::AudioBuffer<float> audio (1, juce::roundToInt (seconds * fileRate));
        audio.clear();

        for (int start = 0; start + 100 < audio.getNumSamples(); start += fileRate)
            for (int i = 0; i < 100; ++i)
                audio.setSample (0, start + i, 0.8f * std::exp (-(float) i / 15.0f) * ((i / 5) % 2 == 0 ? 1.0f : -1.0f));

        write (audio, fileRate);
        run ("t = track.add('Clicks'); c = audio.add(t, '" + file.getFile().getFullPathName().toStdString() + "', at=1, tempo=60); c.loop = off");
    }

    void write (const juce::AudioBuffer<float>& audio, int fileRate) const
    {
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = file.getFile().createOutputStream();
        const auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (fileRate).withNumChannels (1).withBitsPerSample (16));
        REQUIRE (writer != nullptr);
        REQUIRE (writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()));
    }

    struct Error { double largest = 0, first = 0, last = 0; int clicks = 0; };

    /** How many milliseconds the clicks are away from their beats. */
    Error measure (double ratio, const test::RenderSettings& settings = {})
    {
        const auto audio = renderAudio (session.project(), settings);
        const double beat = 1.0 / ratio, rate = settings.sampleRate;
        Error result;

        // The very first click has nothing before it to line up with.
        for (int n = std::max (1, (int) std::ceil (settings.from / beat)); ; ++n)
        {
            const double expected = n * beat - settings.from;
            const auto from = (int) ((expected - 0.45 * beat) * rate), to = (int) ((expected + 0.45 * beat) * rate);
            if (from < 0) continue;
            if (to >= audio.getNumSamples()) break;

            int loudest = from;
            for (int i = from; i < to; ++i)
                if (std::abs (audio.getSample (0, i)) > std::abs (audio.getSample (0, loudest))) loudest = i;

            const double error = (loudest / rate - expected) * 1000.0;
            if (result.clicks++ == 0) result.first = error;
            result.last = error;
            if (std::abs (error) > std::abs (result.largest)) result.largest = error;
        }

        UNSCOPED_INFO ("ratio " << ratio << ", block " << settings.blockSize << ": first " << result.first << " ms, last " << result.last
                       << " ms, largest " << result.largest << " ms of " << result.clicks);
        return result;
    }

    void setRatio (double ratio)        { run ("song.tempo = " + std::to_string (60.0 * ratio)); }
};
}

TEST_CASE_METHOD (Fixture, "stretched audio stays on the beat", "[stretch]")
{
    const double ratio = GENERATE (0.5, 0.8, 0.9, 1.077, 1.5);
    addClicks (40.0);
    setRatio (ratio);

    for (int blockSize : { 64, 512, 2048 })
    {
        const auto error = measure (ratio, { .blockSize = blockSize });
        CHECK (error.clicks >= 38);
        CHECK (std::abs (error.largest) < 3.0);
    }

    // Starting somewhere in the middle of the clip has to land on the same beats.
    CHECK (std::abs (measure (ratio, { .from = 7.3 }).largest) < 3.0);
}

TEST_CASE_METHOD (Fixture, "audio stays on the beat at any sample rate", "[stretch]")
{
    struct Case { int file; double song, ratio; };
    const auto c = GENERATE (Case { 44100, 48000, 1 }, Case { 44100, 96000, 1 }, Case { 44100, 192000, 1 }, Case { 48000, 44100, 1 }, Case { 96000, 44100, 1 },
                             Case { 44100, 48000, 0.9 }, Case { 48000, 44100, 1.077 }, Case { 44100, 96000, 1.5 });
    const bool isLooped = GENERATE (false, true);
    INFO ("a file at " << c.file << " in a song at " << c.song << (isLooped ? ", looped" : ""));
    addClicks (isLooped ? 3.0 : 40.0, c.file);
    if (isLooped) run ("c1.loop = on; c1.len = 40");
    setRatio (c.ratio);

    // Without stretching, what is left is the time between the click's own samples.
    const double allowed = c.ratio == 1 ? 0.15 : 3.0;

    for (int blockSize : { 64, 512, 2048 })
    {
        const auto error = measure (c.ratio, { .blockSize = blockSize, .sampleRate = c.song });
        CHECK (error.clicks >= 38);
        CHECK (std::abs (error.largest) < allowed);
    }

    CHECK (std::abs (measure (c.ratio, { .from = 7.3, .sampleRate = c.song }).largest) < allowed);
}

TEST_CASE_METHOD (Fixture, "stretched audio stays on the beat for ten minutes", "[.stretch-long]")
{
    const double ratio = GENERATE (0.5, 0.8, 0.9, 1.077, 1.5);
    addClicks (600.0 * ratio);
    setRatio (ratio);
    const auto error = measure (ratio);
    WARN ("ratio " << ratio << ": largest " << error.largest << " ms, last " << error.last << " ms of " << error.clicks << " clicks");
    CHECK (std::abs (error.largest) < 3.0);
}

TEST_CASE ("stretching uses as much sound as it should", "[stretch]")
{
    const float ratio = GENERATE (0.5f, 0.8f, 0.9f, 1.077f, 1.5f);
    constexpr int blockSize = 256, numBlocks = 4000;

    te::TimeStretcher stretcher;
    stretcher.initialise (44100, blockSize, 1, te::TimeStretcher::defaultMode, {}, true);
    stretcher.setSpeedAndPitch (1.0f / ratio, 0);

    std::vector<float> in ((std::size_t) stretcher.getMaxFramesNeeded()), out ((std::size_t) blockSize);
    const float* const ins[] = { in.data() };
    float* const outs[] = { out.data() };
    double used = 0;

    for (int i = 0; i < numBlocks; ++i)
    {
        const int needed = stretcher.getFramesNeeded();
        CHECK (needed <= stretcher.getMaxFramesNeeded());
        stretcher.processData (ins, needed, outs);
        used += needed;
    }

    CHECK (std::abs (used - (double) numBlocks * blockSize * ratio) < 2.0);
}
