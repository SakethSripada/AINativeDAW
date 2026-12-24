#include "commands/SessionFixture.h"
#include "EngineFixture.h"
#include "engine/SoundPlayer.h"
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace daw;
using Catch::Matchers::WithinAbs;

namespace
{
/** Writes clicks, or a sine if there is a frequency, and prepares it. */
struct Source
{
    juce::TemporaryFile file { ".wav" };

    Source (double rate, double seconds, const std::function<float (double)>& at)
    {
        juce::AudioBuffer<float> audio (1, (int) (rate * seconds));
        for (int i = 0; i < audio.getNumSamples(); ++i) audio.setSample (0, i, at (i / rate));
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = file.getFile().createOutputStream();
        const auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (1).withBitsPerSample (24));
        REQUIRE (writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()));
    }

    std::shared_ptr<const SoundPlayer::Sound> prepare (double rate, double stretch = 1, double pitch = 0, juce::Range<double> part = {})
    {
        const auto sound = SoundPlayer::prepare ({ file.getFile(), part, stretch, pitch }, rate);
        REQUIRE (sound);
        return *sound;
    }
};

/** Time of the loudest sample in a part. */
double peakTime (const juce::AudioBuffer<float>& audio, double rate, double from, double to)
{
    int best = (int) (from * rate);
    for (int i = best; i < juce::jmin (audio.getNumSamples(), (int) (to * rate)); ++i)
        if (std::abs (audio.getSample (0, i)) > std::abs (audio.getSample (0, best))) best = i;
    return best / rate;
}

double frequencyOf (const juce::AudioBuffer<float>& audio, double rate)
{
    int crossings = 0;
    const int from = audio.getNumSamples() / 4, to = from * 3;
    for (int i = from; i < to; ++i) if (audio.getSample (0, i) < 0 && audio.getSample (0, i + 1) >= 0) ++crossings;
    return crossings * rate / (to - from);
}
}

TEST_CASE ("a sound is prepared in time and in tune", "[player]")
{
    const auto sine = [] (double t) { return 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 440 * t); };
    const auto clicks = [] (double t) { return std::abs (t - 0.5) < 0.002 || std::abs (t - 1.5) < 0.002 ? 0.8f : 0.0f; };

    Source tone (44100, 2, sine), ticks (44100, 2, clicks);
    CHECK_THAT (tone.prepare (48000)->audio.getNumSamples() / 48000.0, WithinAbs (2.0, 0.001));
    CHECK_THAT (frequencyOf (tone.prepare (48000)->audio, 48000), WithinAbs (440, 2));
    CHECK_THAT (frequencyOf (tone.prepare (44100, 1, 12)->audio, 44100), WithinAbs (880, 5));
    CHECK_THAT (frequencyOf (tone.prepare (44100, 1.5)->audio, 44100), WithinAbs (440, 4));

    for (double stretch : { 1.0, 0.75, 1.5 })
    {
        INFO ("stretched by " << stretch);
        const auto sound = ticks.prepare (48000, stretch);
        CHECK_THAT (sound->audio.getNumSamples() / 48000.0, WithinAbs (2.0 * stretch, 0.001));
        CHECK_THAT (peakTime (sound->audio, 48000, 0, stretch), WithinAbs (0.5 * stretch, stretch == 1.0 ? 0.004 : 0.012));
        CHECK_THAT (peakTime (sound->audio, 48000, stretch, 2 * stretch), WithinAbs (1.5 * stretch, stretch == 1.0 ? 0.004 : 0.012));
    }

    CHECK_THAT (peakTime (ticks.prepare (44100, 1, 0, { 1.25, 2 })->audio, 44100, 0, 0.75), WithinAbs (0.25, 0.004));
    CHECK_FALSE (SoundPlayer::prepare ({ juce::File ("/nowhere/x.wav") }, 44100));
}

namespace
{
struct PlayerFixture : test::EngineFixture
{
    juce::AudioDeviceManager device;
    SoundPlayer player { device };
    juce::AudioBuffer<float> out { 2, 480 };
    double now = 1000;

    /** 10 ms at a time, as a sound card at 48 kHz would. */
    float next()
    {
        player.render (out.getArrayOfWritePointers(), 2, 480, now);
        now += 10;
        return out.getMagnitude (0, 480);
    }

    void playAndWait (const juce::File& file, double beatAt = 0, double beatLength = 0)
    {
        player.play ({ file, {}, 1, 0, beatAt, beatLength });
        CHECK (player.isPlaying());
        player.finishLoading();
    }
};
}

TEST_CASE_METHOD (PlayerFixture, "sounds play one at a time, without clicks between them", "[player]")
{
    Source loud (48000, 1, [] (double) { return 0.8f; }), quiet (48000, 0.1, [] (double) { return 0.2f; });
    CHECK (next() == 0.0f);
    CHECK_FALSE (player.isPlaying());

    playAndWait (loud.file.getFile());
    CHECK_THAT (next(), WithinAbs (0.8, 0.001));
    REQUIRE (player.position());
    CHECK_THAT (*player.position(), WithinAbs (0.01, 0.0001));

    playAndWait (quiet.file.getFile());
    next();
    float largest = 0;
    for (int i = 1; i < 480; ++i) largest = juce::jmax (largest, std::abs (out.getSample (0, i) - out.getSample (0, i - 1)));
    CHECK (largest < 0.01f);
    CHECK_THAT (next(), WithinAbs (0.2, 0.001));

    for (int i = 0; i < 9; ++i) next();
    CHECK (next() == 0.0f);
    CHECK_FALSE (player.isPlaying());

    playAndWait (loud.file.getFile());
    next();
    player.stop();
    next();
    CHECK (next() == 0.0f);
    CHECK_FALSE (player.isPlaying());
}

TEST_CASE_METHOD (PlayerFixture, "a sound waits for the next beat, also when reading took longer", "[player]")
{
    Source tone (48000, 1, [] (double) { return 0.5f; });
    now = 1000;
    playAndWait (tone.file.getFile(), 900, 400);            // beats at 900, 1300, 1700
    for (int i = 0; i < 30; ++i) CHECK (next() == 0.0f);
    CHECK (player.isPlaying());
    CHECK_FALSE (player.position());
    next();
    CHECK (std::abs (out.getSample (0, 0) - 0.5f) < 0.001f);
}

TEST_CASE_METHOD (PlayerFixture, "a file that can't be played says so", "[player]")
{
    juce::String problem;
    player.onProblem = [&] (juce::String p) { problem = p; };
    playAndWait (juce::File ("/nowhere/kick.wav"));
    CHECK (problem == "'kick.wav' can't be played");
    CHECK_FALSE (player.isPlaying());
}

namespace
{
/** Ends the message loop, which only one part of a process can do, so that each rate has a test of its own. */
void checkMadeSound (PlayerFixture& f, double rate)
{
    juce::WaitableEvent isHeard, mayGoOn;
    SoundPlayer::Request request;
    request.maker = SoundPlayer::Request::Maker { rate, 0.5, [&] (const SoundPlayer::Request::Add& add) -> Status
    {
        std::vector<float> piece (512);
        for (int i = 0; i < 40; ++i)
        {
            for (std::size_t k = 0; k < piece.size(); ++k) piece[k] = 0.5f * (float) std::sin (juce::MathConstants<double>::twoPi * 440 * (double) (i * 512 + (int) k) / rate);
            if (! add (piece.data(), piece.data(), 512)) break;
            if (i == 12) { isHeard.signal(); mayGoOn.wait (5000); }
        }
        return Ok {};
    } };

    f.player.play (std::move (request));
    REQUIRE (isHeard.wait (5000));
    test::SessionFixture::runMessages();
    f.next();
    CHECK (f.next() > 0.4f);

    // Where nothing has been made yet it waits, instead of playing on into nothing.
    for (int i = 0; i < 30; ++i) f.next();
    CHECK (f.next() == 0.0f);
    mayGoOn.signal();
    f.player.finishLoading();
    f.next();
    CHECK (f.next() > 0.4f);

    int crossings = 0;
    for (int i = 1; i < 480; ++i) crossings += (f.out.getSample (0, i) > 0) != (f.out.getSample (0, i - 1) > 0) ? 1 : 0;
    CHECK (crossings >= 8);
    CHECK (crossings <= 10);                        // 440 Hz at either rate
}
}

TEST_CASE_METHOD (PlayerFixture, "a sound that is made on the spot is heard before it is finished", "[player]")     { checkMadeSound (*this, 48000); }
TEST_CASE_METHOD (PlayerFixture, "a made sound keeps its pitch at another sample rate", "[player]")                 { checkMadeSound (*this, 44100); }
