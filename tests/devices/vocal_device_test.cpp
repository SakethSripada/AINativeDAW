#include "commands/SessionFixture.h"
#include "devices/DevicePlugin.h"
#include "dsp/pitch/VoicePitchTracker.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::devices;
using Catch::Approx;

namespace
{
/** The pitch that a device makes of a buzz, after a second. */
float pitchAfter (te::Plugin& plugin, double sung)
{
    juce::AudioBuffer<float> audio { 2, 512 };
    te::MidiMessageArray midi;
    dsp::VoicePitchTracker tracker;
    tracker.prepare (48000, { 65, 1000 });
    double phase = 0;
    float found = -1;

    for (int position = 0; position < 48000; position += 512)
    {
        for (int i = 0; i < 512; ++i)
        {
            phase += 440.0 * std::exp2 ((sung - 69.0) / 12.0) / 48000.0;
            const double cycle = phase - std::floor (phase);
            const auto x = (float) (0.5 * std::exp (-6.0 * cycle) * std::sin (31.4159 * cycle));
            audio.setSample (0, i, x);
            audio.setSample (1, i, x);
        }

        plugin.applyToBuffer ({ &audio, juce::AudioChannelSet::stereo(), 0, 512, &midi, 0.0,
                                { te::TimePosition::fromSamples (position, 48000), te::TimePosition::fromSamples (position + 512, 48000) }, true, false, false, false });

        for (int i = 0; i < 512; ++i)
            if (tracker.push (audio.getSample (0, i)) && tracker.reading().isVoiced)
                found = (float) (69.0 + 12.0 * std::log2 (48000.0 / tracker.reading().period / 440.0));
    }

    return found;
}
}

TEST_CASE_METHOD (test::SessionFixture, "tune sings in the key of the song, also when that changes", "[devices][tune]")
{
    REQUIRE (session.run ("song.key = 'C'\nt = track.add('Voice')\nd = device.add(t, 'tune')\nd.retune = 0", {}));
    auto& plugin = *session.project().device (1);
    plugin.baseClassInitialise ({ te::TimePosition(), 48000.0, 512 });
    CHECK (pitchAfter (plugin, 61.2) == Approx (62).margin (0.05));

    REQUIRE (session.run ("song.key = 'C#m'", {}));
    CHECK (pitchAfter (plugin, 61.2) == Approx (61).margin (0.05));

    plugin.baseClassDeinitialise();
}
