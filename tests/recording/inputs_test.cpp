#include "EngineFixture.h"
#include "recording/Inputs.h"

using namespace daw;

namespace
{
/** A sound card with a microphone that needs no hardware. */
struct Card final : juce::AudioIODevice
{
    Card (const juce::String& name, bool canRecord) : AudioIODevice (name, "Pretend"), records (canRecord) {}

    juce::StringArray getOutputChannelNames() override                  { return { "Left", "Right" }; }
    juce::StringArray getInputChannelNames() override                   { return records ? juce::StringArray { "Input 1" } : juce::StringArray(); }
    juce::Array<double> getAvailableSampleRates() override              { return { 44100.0 }; }
    juce::Array<int> getAvailableBufferSizes() override                 { return { 512 }; }
    int getDefaultBufferSize() override                                 { return 512; }
    juce::String open (const juce::BigInteger& in, const juce::BigInteger& out, double, int) override { inputs = in; outputs = out; opened = true; return {}; }
    void close() override                                               { opened = false; }
    bool isOpen() override                                              { return opened; }
    void start (juce::AudioIODeviceCallback* c) override                { callback = c; if (c != nullptr) c->audioDeviceAboutToStart (this); }
    void stop() override                                                { if (auto* c = std::exchange (callback, nullptr)) c->audioDeviceStopped(); }
    bool isPlaying() override                                           { return callback != nullptr; }
    juce::String getLastError() override                                { return {}; }
    int getCurrentBufferSizeSamples() override                          { return 512; }
    double getCurrentSampleRate() override                              { return 44100.0; }
    int getCurrentBitDepth() override                                   { return 24; }
    juce::BigInteger getActiveOutputChannels() const override           { return outputs; }
    juce::BigInteger getActiveInputChannels() const override            { return inputs; }
    int getOutputLatencyInSamples() override                            { return 0; }
    int getInputLatencyInSamples() override                             { return 0; }

    juce::BigInteger inputs, outputs;
    juce::AudioIODeviceCallback* callback = nullptr;
    const bool records;
    bool opened = false;
};

struct Cards final : juce::AudioIODeviceType
{
    Cards() : AudioIODeviceType ("Pretend") {}

    void scanForDevices() override                                      {}
    juce::StringArray getDeviceNames (bool isInput) const override      { return { isInput ? "Desk microphone" : "Speakers" }; }
    int getDefaultDeviceIndex (bool) const override                     { return 0; }
    int getIndexOfDevice (juce::AudioIODevice* d, bool) const override  { return d != nullptr ? 0 : -1; }
    bool hasSeparateInputsAndOutputs() const override                   { return true; }
    juce::AudioIODevice* createDevice (const juce::String& out, const juce::String& in) override { return new Card (out.isNotEmpty() ? out : in, in.isNotEmpty()); }
};
}

TEST_CASE_METHOD (test::EngineFixture, "the microphone is there the first time the inputs are opened", "[recording]")
{
    auto& devices = engine->getDeviceManager();
    devices.deviceManager.addAudioDeviceType (std::make_unique<Cards>());
    devices.deviceManager.setCurrentAudioDeviceType ("Pretend", true);
    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.outputDeviceName = "Speakers";
    REQUIRE (devices.deviceManager.initialise (0, 2, nullptr, false, {}, &setup).isEmpty());
    devices.deviceManager.dispatchPendingMessages();
    devices.dispatchPendingUpdates();

    const auto project = newProject();
    recording::Inputs inputs (*project);
    REQUIRE (inputs.audioInputs().empty());

    // No message is handled in between, as when a click opens the list.
    const auto opened = inputs.openAudioInputs();
    INFO ((opened ? "" : opened.error().message));
    REQUIRE (opened);
    REQUIRE (! inputs.audioInputs().empty());
    CHECK (inputs.audioInputs().front().name == "Desk microphone");
}
