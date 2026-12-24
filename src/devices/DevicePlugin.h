#pragma once

#include "devices/Catalog.h"
#include "devices/NoteInput.h"
#include "dsp/core/Handoff.h"

namespace daw::devices
{
namespace te = tracktion;

/** A device parameter as Tracktion sees it, so it can be automated and modulated. */
class DeviceParameter final : public te::AutomatableParameter
{
public:
    DeviceParameter (te::AutomatableEditItem&, const dsp::ParameterInfo&, juce::ValueTree values);
    ~DeviceParameter() override;

    const dsp::ParameterInfo& info;
    std::function<void()> onFixedValueChanged;          // for parameters that can't be automated

    void loadFrom (const juce::ValueTree& values);

    bool isDiscrete() const override                    { return ! info.choices.empty(); }
    int getNumberOfStates() const override              { return (int) info.choices.size(); }
    float getValueForState (int state) const override   { return (float) state; }
    int getStateForValue (float value) const override   { return juce::roundToInt (value); }
    float snapToState (float value) const override      { return isDiscrete() ? std::round (value) : value; }
    std::optional<float> getDefaultValue() const override { return info.defaultValue; }
    bool hasLabels() const override                     { return isDiscrete(); }
    juce::String getLabelForValue (float) const override;
    juce::StringArray getAllLabels() const override;

private:
    juce::CachedValue<float> stored;

    void parameterChanged (float, bool byAutomation) override;
};

/** The parameter that switches a device off without a click. People and scripts see it as "active". */
inline constexpr std::string_view bypassId = "bypass";

/** Waits for every sample in the project. Call before rendering. */
void waitForSamples (te::Edit&);

/** Hosts any dsp::Processor in Tracktion. Which one is a property of its state, so there
    is one plugin type for all of them. A type this version doesn't know passes audio
    through and keeps its settings. */
class DevicePlugin final : public te::Plugin
{
public:
    static const char* xmlTypeName;
    static juce::ValueTree createState (std::string_view deviceType);

    explicit DevicePlugin (te::PluginCreationInfo);
    ~DevicePlugin() override;

    const DeviceType* type() const                              { return deviceType; }
    const std::vector<DeviceParameter*>& parameters() const     { return parameterList; }
    const dsp::Processor* processor() const                     { return device.get(); }

    /** For displays, which switch a device's audio taps on and off. Everything else goes through parameters. */
    dsp::Processor* processor()                                 { return device.get(); }

    /** Switches the device off without a click or a change of latency. Null for devices
        without one, which use the engine's own switch. */
    DeviceParameter* bypassParameter() const;

    /** Null for devices that don't play files. */
    const SampleLoader* sampleLoader() const                    { return loader.get(); }

    juce::String getName() const override;
    juce::String getPluginType() override                       { return xmlTypeName; }
    juce::String getSelectableDescription() override            { return getName(); }
    juce::String getVendor() override                           { return {}; }

    bool isSynth() override                                     { return device != nullptr && device->isInstrument(); }
    bool takesMidiInput() override                              { return device != nullptr && device->takesNotes(); }
    bool producesAudioWhenNoAudioInput() override;
    bool noTail() override                                      { return getTailLength() <= 0.0; }
    double getTailLength() const override                       { return device != nullptr ? device->tailSeconds() : 0.0; }
    double getLatencySeconds() override                         { return latencySamples / sampleRate; }
    BusLayout getBusses() const override;
    void getChannelNames (juce::StringArray*, juce::StringArray*) override;
    int getNumOutputChannelsGivenInputs (int) override          { return 2; }

    void initialise (const te::PluginInitialisationInfo&) override;
    void initialiseWithoutStopping (const te::PluginInitialisationInfo&) override   { updateChokes(); }
    void deinitialise() override {}
    void reset() override;
    void midiPanic() override                                   { reset(); }
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

private:
    const DeviceType* deviceType = nullptr;
    std::unique_ptr<dsp::Processor> device;
    std::vector<DeviceParameter*> parameterList;        // owned by the base class
    std::vector<float> appliedValues;                   // what the device was last given; NaN before the first time

    /** Held while the device is processing or being prepared. The audio thread only ever tries. */
    juce::SpinLock deviceLock;
    NoteInput noteInput;
    dsp::Handoff<std::vector<double>> chokeBeats;       // when another track cuts this one off, in song order
    te::tempo::Sequence::Position songPosition;
    double sampleRate = 44100;
    int maxBlockSize = 512;
    std::atomic<int> latencySamples { 0 };
    std::atomic<bool> resetRequested { false };

    std::atomic<bool> isSidechainRouted { false };      // otherwise a device listens to its own input
    std::unique_ptr<SampleLoader> loader;               // after the device, which it writes to

    void loadSample();
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void prepareDevice();
    void updateChokes();
    void fixedValueChanged();
    void applyParameters (bool includingFixed);
    std::size_t findChokes (const te::PluginRenderContext&, std::span<int> samples);
    void processInChunks (const te::PluginRenderContext&, dsp::Transport, std::span<const dsp::NoteEvent>);
};
}
