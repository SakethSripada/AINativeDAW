#include "commands/SessionFixture.h"
#include "engine/Comparison.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
constexpr int blockSize = 512;
constexpr double sampleRate = 44100.0;

/** A device that is run by hand, and a song whose sound is different at every moment. */
struct Fixture : test::SessionFixture
{
    te::HostedAudioDeviceInterface& device = engine->getDeviceManager().getHostedAudioDeviceInterface();
    juce::TemporaryFile sample { ".wav" };
    std::unique_ptr<commands::Session> other;
    std::unique_ptr<Transport> transport;
    std::unique_ptr<Comparison> comparison;

    Fixture()
    {
        device.initialise ({});
        device.prepareToPlay (sampleRate, blockSize);
        engine->getDeviceManager().dispatchPendingUpdates();
        writeNoise();
        run ("a = track.add('Noise'); s = device.add(a, 'sampler'); s.velocity = 0%; s.sample = '" + sample.getFile().getFullPathName().toStdString()
             + "'; clip.add(a, at=1, len=4bar, notes='1 2 3 4 | 1 2 3 4 | 1 2 3 4 | 1 2 3 4')");
    }

    void writeNoise()
    {
        juce::AudioBuffer<float> audio (1, (int) sampleRate);
        juce::Random random (1);
        for (int i = 0; i < audio.getNumSamples(); ++i) audio.setSample (0, i, (random.nextFloat() - 0.5f) * 0.4f);
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = sample.getFile().createOutputStream();
        const auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (1).withBitsPerSample (24));
        REQUIRE (writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()));
    }

    /** Opens the song and a copy that a script has changed. */
    Status compareWith (const std::string& script)
    {
        other = std::make_unique<commands::Session> (openProject (*engine, session.project().edit().state.createCopy()));
        if (! script.empty())
            if (const auto done = other->run (script, {}); ! done) FAIL (done.error().message);
        for (auto* s : { &session, other.get() }) devices::waitForSamples (s->project().edit());

        transport = std::make_unique<Transport> (session.project());
        auto created = Comparison::create (*transport, session.project(), other->project());
        if (! created) return created.error();
        comparison = std::move (*created);

        // Without a message loop nothing else applies the output stages.
        for (auto* s : { &session, other.get() }) s->project().edit().getTransport().ensureContextAllocated (true);
        return Ok {};
    }

    juce::AudioBuffer<float> play (int numBlocks)
    {
        juce::AudioBuffer<float> all (2, numBlocks * blockSize), block (2, blockSize);
        juce::MidiBuffer midi;

        for (int i = 0; i < numBlocks; ++i)
        {
            block.clear();
            device.processBlock (block, midi);
            for (int c = 0; c < 2; ++c) all.copyFrom (c, i * blockSize, block, c, 0, blockSize);
            if (comparison != nullptr) comparison->update();
        }

        return all;
    }

    ~Fixture()
    {
        comparison.reset();
        transport.reset();
    }
};

float largestDifference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, int from)
{
    float largest = 0;
    for (int i = from; i < a.getNumSamples(); ++i) largest = std::max (largest, std::abs (a.getSample (0, i) - b.getSample (0, i)));
    return largest;
}
}

TEST_CASE_METHOD (Fixture, "an unchanged alternative sounds the same as the original at every sample", "[comparison]")
{
    REQUIRE (compareWith ({}));
    comparison->setMatchesLoudness (false);
    transport->setLoopRange ({ 0, session.project().ticksPerBar() });
    transport->setLooping (true);

    // The same song from the same place, once with switching and once without.
    const auto record = [&] (bool shouldSwitch)
    {
        transport->setPosition (0);
        transport->play();
        juce::AudioBuffer<float> all (2, 300 * blockSize);

        for (int i = 0; i < 10; ++i)
        {
            comparison->listenToAlternative (shouldSwitch && i % 2 == 1);
            const auto part = play (30);
            for (int c = 0; c < 2; ++c) all.copyFrom (c, i * 30 * blockSize, part, c, 0, part.getNumSamples());
        }

        transport->stop();
        play (4);
        return all;
    };

    const auto original = record (false), switched = record (true);
    CHECK (original.getMagnitude (0, original.getNumSamples()) > 0.1f);

    // The loop of two seconds passes twice in this time.
    CHECK (largestDifference (original, switched, 4 * blockSize) < 0.001f);
}

TEST_CASE_METHOD (Fixture, "the alternative is heard only when it is wanted, and follows a jump", "[comparison]")
{
    REQUIRE (compareWith ("t1.vol = -60"));
    comparison->setMatchesLoudness (false);
    transport->play();
    CHECK (play (40).getMagnitude (0, 20 * blockSize, 20 * blockSize) > 0.05f);

    comparison->listenToAlternative (true);
    CHECK (play (40).getMagnitude (0, 20 * blockSize, 20 * blockSize) < 0.01f);

    transport->setPosition (session.project().ticksPerBar() * 2);
    CHECK (play (40).getMagnitude (0, 20 * blockSize, 20 * blockSize) < 0.01f);
    CHECK (std::abs (transport->position() - comparison->alternativeTransport().position()) < 20);

    // Stopping brings the original back, for notes that are tried out.
    transport->stop();
    play (4);
    CHECK (! transport->sharedPlayback()->isInStep);

    transport->play();
    comparison.reset();
    CHECK (play (40).getMagnitude (0, 20 * blockSize, 20 * blockSize) > 0.05f);
}

TEST_CASE_METHOD (Fixture, "a louder alternative is turned down to match", "[comparison]")
{
    REQUIRE (compareWith ("t1.vol = 4"));
    transport->play();
    CHECK (! comparison->loudnessDifference());
    play (200);
    REQUIRE (comparison->loudnessDifference());
    CHECK (*comparison->loudnessDifference() == Approx (4.0f).margin (0.2));

    const auto original = play (100).getRMSLevel (0, 0, 100 * blockSize);
    comparison->listenToAlternative (true);
    play (4);
    CHECK (play (100).getRMSLevel (0, 0, 100 * blockSize) == Approx (original).epsilon (0.05));

    comparison->setMatchesLoudness (false);
    play (4);
    CHECK (play (100).getRMSLevel (0, 0, 100 * blockSize) == Approx (original * 1.585).epsilon (0.05));
}

TEST_CASE_METHOD (Fixture, "another tempo can't be compared side by side", "[comparison]")
{
    const auto status = compareWith ("song.tempo = 100");
    REQUIRE (! status);
    CHECK (contains (status.error().message, "changes the tempo"));
}
