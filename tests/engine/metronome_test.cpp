#include "engine/Metronome.h"
#include "recording/Studio.h"

using namespace daw;
using Catch::Approx;

TEST_CASE ("the metronome's clicks are short notes, higher on the first beat of a bar", "[engine][metronome]")
{
    const auto crossings = [] (const juce::AudioBuffer<float>& b)
    {
        int count = 0;
        for (int n = 1; n < b.getNumSamples() / 2; ++n) count += (b.getSample (0, n) >= 0.0f) != (b.getSample (0, n - 1) >= 0.0f);
        return count;
    };

    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        const auto first = metronome::makeClick (true, rate), other = metronome::makeClick (false, rate);
        CHECK (crossings (first) > crossings (other));

        for (auto* click : { &first, &other })
        {
            CHECK (click->getNumSamples() == Approx (0.06 * rate).margin (1));
            CHECK (click->getMagnitude (0, click->getNumSamples()) == Approx (metronome::peak));
            CHECK (click->getSample (0, 0) == 0.0f);
            CHECK (std::abs (click->getSample (0, click->getNumSamples() - 1)) < 1e-4f);
        }
    }
}

TEST_CASE_METHOD (test::Studio, "the metronome is as loud as chosen, and no part of the song's loudness", "[engine][metronome]")
{
    using metronome::Volume;
    const auto peakOfClicks = [&]
    {
        transport.setPosition (0);
        transport.restartLoudness();
        transport.play();
        float highest = 0.0f;
        juce::AudioBuffer<float> audio (2, blockSize);
        juce::MidiBuffer midi;
        for (int i = 0; i < 200; ++i)
        {
            audio.clear();
            card.processBlock (audio, midi);
            highest = std::max (highest, audio.getMagnitude (0, blockSize));
        }

        transport.stop();
        return juce::Decibels::gainToDecibels (highest);
    };

    transport.setMetronome (true);
    transport.setMetronomeVolume (Volume::normal);
    CHECK (peakOfClicks() == Approx (-12.0).margin (0.5));
    CHECK (transport.loudness().truePeak < -90.0f);

    for (auto [volume, level] : { std::pair { Volume::quiet, -18.0 }, { Volume::loud, -7.5 } })
    {
        transport.setMetronomeVolume (volume);
        CHECK (transport.metronomeVolume() == volume);
        CHECK (peakOfClicks() == Approx (level).margin (0.5));
    }

    // The next project has the same.
    CHECK (Transport (session.project()).metronomeVolume() == Volume::loud);
    transport.setMetronomeVolume (Volume::normal);
}
