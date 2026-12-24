#include "EngineFixture.h"
#include "recording/Inputs.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;

namespace
{
/** Speakers and a microphone that are separate devices, as on most computers. */
struct Card final : juce::AudioIODevice
{
    explicit Card (bool hasInput) : AudioIODevice ("Card", "Test"), numInputs (hasInput ? 1 : 0) {}

    juce::StringArray getOutputChannelNames() override              { return { "Left", "Right" }; }
    juce::StringArray getInputChannelNames() override               { return numInputs > 0 ? juce::StringArray { "Microphone" } : juce::StringArray(); }
    juce::Array<double> getAvailableSampleRates() override          { return { 44100.0 }; }
    juce::Array<int> getAvailableBufferSizes() override             { return { 512 }; }
    int getDefaultBufferSize() override                             { return 512; }
    juce::String open (const juce::BigInteger&, const juce::BigInteger&, double, int) override      { isRunning = true; return {}; }
    void close() override                                           { stop(); isRunning = false; }
    bool isOpen() override                                          { return isRunning; }
    void start (juce::AudioIODeviceCallback* c) override            { callback = c; if (c != nullptr) c->audioDeviceAboutToStart (this); }
    void stop() override                                            { if (auto* c = std::exchange (callback, nullptr)) c->audioDeviceStopped(); }
    bool isPlaying() override                                       { return callback != nullptr; }
    juce::String getLastError() override                            { return {}; }
    int getCurrentBufferSizeSamples() override                      { return 512; }
    double getCurrentSampleRate() override                          { return 44100.0; }
    int getCurrentBitDepth() override                               { return 24; }
    juce::BigInteger getActiveOutputChannels() const override       { return 3; }
    juce::BigInteger getActiveInputChannels() const override        { return numInputs; }
    int getOutputLatencyInSamples() override                        { return 0; }
    int getInputLatencyInSamples() override                         { return 0; }

    int numInputs;
    bool isRunning = false;
    juce::AudioIODeviceCallback* callback = nullptr;
};

struct Cards final : juce::AudioIODeviceType
{
    Cards() : AudioIODeviceType ("Test") {}
    void scanForDevices() override                                                  {}
    juce::StringArray getDeviceNames (bool isInput) const override                  { return { isInput ? "Microphone" : "Speakers" }; }
    int getDefaultDeviceIndex (bool) const override                                 { return 0; }
    int getIndexOfDevice (juce::AudioIODevice* d, bool) const override              { return d != nullptr ? 0 : -1; }
    bool hasSeparateInputsAndOutputs() const override                               { return true; }
    juce::AudioIODevice* createDevice (const juce::String&, const juce::String& input) override     { return new Card (input.isNotEmpty()); }
};
}

TEST_CASE_METHOD (test::EngineFixture, "the microphone can be used as soon as it is opened", "[recording]")
{
    const auto project = newProject();
    auto& devices = engine->getDeviceManager();
    devices.deviceManager.addAudioDeviceType (std::make_unique<Cards>());
    devices.deviceManager.setCurrentAudioDeviceType ("Test", true);
    juce::AudioDeviceManager::AudioDeviceSetup setup;
    setup.outputDeviceName = "Speakers";
    REQUIRE (devices.deviceManager.setAudioDeviceSetup (setup, true).isEmpty());

    recording::Inputs inputs { *project };
    REQUIRE (inputs.audioInputs().empty());
    CHECK (inputs.openAudioInputs());                   // the first time, not only when it is tried again
    CHECK (inputs.audioInputs().size() == 1);
}
