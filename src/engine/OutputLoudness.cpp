#include "OutputLoudness.h"

namespace daw
{
namespace te = tracktion;

namespace
{
/** The engine runs one processor over its whole output. This one only listens. */
class Listener final : public juce::AudioProcessor
{
public:
    explicit Listener (std::shared_ptr<OutputLoudness> m) : meter (std::move (m)) {}

    const std::shared_ptr<OutputLoudness> meter;

    void prepareToPlay (double rate, int) override      { if (rate > 0.0) meter->prepare (rate); }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override
    {
        if (buffer.getNumChannels() == 0) return;
        meter->process (buffer.getReadPointer (0), buffer.getReadPointer (juce::jmin (1, buffer.getNumChannels() - 1)), buffer.getNumSamples());
    }

    const juce::String getName() const override                     { return "Loudness"; }
    double getTailLengthSeconds() const override                    { return 0.0; }
    bool acceptsMidi() const override                               { return false; }
    bool producesMidi() const override                              { return false; }
    juce::AudioProcessorEditor* createEditor() override             { return nullptr; }
    bool hasEditor() const override                                 { return false; }
    int getNumPrograms() override                                   { return 1; }
    int getCurrentProgram() override                                { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override                { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}
};
}

std::shared_ptr<OutputLoudness> OutputLoudness::of (te::Engine& engine)
{
    auto& devices = engine.getDeviceManager();
    if (auto* listener = dynamic_cast<Listener*> (devices.getGlobalOutputAudioProcessor())) return listener->meter;

    auto meter = std::make_shared<OutputLoudness>();
    meter->prepare (48000.0);                           // until a device says otherwise
    devices.setGlobalOutputAudioProcessor (std::make_unique<Listener> (meter));
    return meter;
}

void OutputLoudness::prepare (double sampleRate)
{
    loudness.prepare (sampleRate);
    for (auto& d : detectors) d.reset();
    highestGain = 0.0f;
    highest = -100.0f;
}

void OutputLoudness::process (const float* left, const float* right, int numSamples)
{
    if (shouldRestart.exchange (false))
    {
        loudness.restartIntegration();
        for (auto& d : detectors) d.reset();                // or the end of what came before counts again
        highestGain = 0.0f;
        highest = -100.0f;
    }

    loudness.process (left, right, numSamples);
    const float before = highestGain;

    for (int n = 0; n < numSamples; ++n)
        highestGain = std::max ({ highestGain, detectors[0].next (left[n], highestGain), detectors[1].next (right[n], highestGain) });

    if (highestGain > before) highest = juce::Decibels::gainToDecibels (highestGain, -100.0f);
}
}
