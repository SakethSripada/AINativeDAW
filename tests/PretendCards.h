#pragma once

#include <juce_audio_devices/juce_audio_devices.h>

namespace daw::test
{
/** A sound card with a microphone that needs no hardware. */
struct Card final : juce::AudioIODevice
{
    Card (const juce::String& name, bool canRecord) : AudioIODevice (name, "Pretend"), records (canRecord) {}

    juce::StringArray getOutputChannelNames() override                  { return getName() == "Studio card" ? juce::StringArray { "1", "2", "3", "4" } : juce::StringArray { "Left", "Right" }; }
    juce::StringArray getInputChannelNames() override                   { return records ? juce::StringArray { "Input 1" } : juce::StringArray(); }
    juce::Array<double> getAvailableSampleRates() override              { return { 44100.0, 48000.0 }; }
    juce::Array<int> getAvailableBufferSizes() override                 { return { 128, 512 }; }
    int getDefaultBufferSize() override                                 { return 512; }
    juce::String open (const juce::BigInteger& in, const juce::BigInteger& out, double r, int b) override { inputs = in; outputs = out; rate = r > 0 ? r : 44100.0; block = b > 0 ? b : 512; opened = true; return {}; }
    void close() override                                               { opened = false; }
    bool isOpen() override                                              { return opened; }
    void start (juce::AudioIODeviceCallback* c) override                { callback = c; if (c != nullptr) c->audioDeviceAboutToStart (this); }
    void stop() override                                                { if (auto* c = std::exchange (callback, nullptr)) c->audioDeviceStopped(); }
    bool isPlaying() override                                           { return callback != nullptr; }
    juce::String getLastError() override                                { return {}; }
    int getCurrentBufferSizeSamples() override                          { return block; }
    double getCurrentSampleRate() override                              { return rate; }
    int getCurrentBitDepth() override                                   { return 24; }
    juce::BigInteger getActiveOutputChannels() const override           { return outputs; }
    juce::BigInteger getActiveInputChannels() const override            { return inputs; }
    int getOutputLatencyInSamples() override                            { return 0; }
    int getInputLatencyInSamples() override                             { return 0; }

    juce::BigInteger inputs, outputs;
    juce::AudioIODeviceCallback* callback = nullptr;
    const bool records;
    double rate = 44100.0;
    int block = 512;
    bool opened = false;
};

struct Cards final : juce::AudioIODeviceType
{
    Cards() : AudioIODeviceType ("Pretend") {}

    void scanForDevices() override                                      {}
    juce::StringArray getDeviceNames (bool isInput) const override      { return isInput ? juce::StringArray { "Desk microphone" } : juce::StringArray { "Speakers", "Studio card" }; }
    int getDefaultDeviceIndex (bool) const override                     { return 0; }
    int getIndexOfDevice (juce::AudioIODevice* d, bool isInput) const override { return d == nullptr ? -1 : isInput ? 0 : getDeviceNames (false).indexOf (d->getName()); }
    bool hasSeparateInputsAndOutputs() const override                   { return true; }
    juce::AudioIODevice* createDevice (const juce::String& out, const juce::String& in) override { return new Card (out.isNotEmpty() ? out : in, in.isNotEmpty()); }
};
}
