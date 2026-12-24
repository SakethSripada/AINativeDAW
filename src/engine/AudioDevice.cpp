#include "AudioDevice.h"

namespace daw
{
void openAudioDevice (te::Engine& engine)
{
    engine.getDeviceManager().initialise (0, 2);
}

AudioDeviceStatus audioDeviceStatus (te::Engine& engine)
{
    AudioDeviceStatus status;
    auto& manager = engine.getDeviceManager().deviceManager;
    auto* device = manager.getCurrentAudioDevice();

    if (device == nullptr)
    {
        juce::StringArray outputs;
        if (auto* type = manager.getCurrentDeviceTypeObject()) outputs = type->getDeviceNames (false);
        const auto wanted = manager.getAudioDeviceSetup().outputDeviceName;
        status.problem = outputs.isEmpty() ? juce::String ("No speakers or headphones were found")
                       : wanted.isNotEmpty() ? wanted + " can't be opened. Another application may be using it"
                                             : juce::String ("No speakers or headphones chosen");
        return status;
    }

    status.name = device->getName();

    if (! device->isOpen())
    {
        status.problem = status.name + " can't be opened. " + device->getLastError();
        return status;
    }

    status.sampleRate = device->getCurrentSampleRate();
    status.blockSize = device->getCurrentBufferSizeSamples();
    status.latencyMs = status.sampleRate > 0 ? 1000.0 * (device->getOutputLatencyInSamples() + status.blockSize) / status.sampleRate : 0.0;
    status.load = engine.getDeviceManager().getCpuUsage();
    return status;
}
}
