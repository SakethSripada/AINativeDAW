#pragma once

#include "devices/Catalog.h"
#include "devices/DataLoader.h"
#include "devices/NoteOutlet.h"
#include "devices/PlayedKeys.h"
#include "devices/SongKey.h"
#include "dsp/core/Handoff.h"
#include "dsp/core/Rest.h"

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

    /** Takes a value back out of the project that is the default again. */
    void saveOnlyIfDifferent()                          { if (getCurrentExplicitValue() == info.defaultValue) stored.resetToDefault(); }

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

    /** What a project says can be anything, if it was written by another version or by hand. */
    float allowed (float) const;

    void parameterChanged (float, bool byAutomation) override;
};

/** The parameter that switches a device off without a click. People and scripts see it as "active". */
inline constexpr std::string_view bypassId = "bypass";

/** Waits for every sample and every other file or text that devices prepare. Call before rendering. */
void waitForSamples (te::Edit&);

/** Hosts any dsp::Processor in Tracktion. Which one is a property of its state, so there
    is one plugin type for all of them. A type this version doesn't know passes audio
    through and keeps its settings. */
class DevicePlugin final : public te::Plugin, private juce::Timer
{
public:
    static const char* xmlTypeName;
    static juce::ValueTree createState (std::string_view deviceType);

    explicit DevicePlugin (te::PluginCreationInfo);
    ~DevicePlugin() override;

    const DeviceType* type() const                              { return deviceType; }
    const std::vector<DeviceParameter*>& parameters() const     { return parameterList; }

    /** By the id that scripts use, which isn't always the engine's paramID. Null if there is none. */
    DeviceParameter* parameter (std::string_view id) const;

    const dsp::Processor* processor() const                     { return device.get(); }

    /** For displays, which switch a device's audio taps on and off. Everything else goes through parameters. */
    dsp::Processor* processor()                                 { return device.get(); }

    /** The notes that reach it, for displays. */
    PlayedKeys& playedKeys()                                    { return keys; }

    /** Whether it has a meter that says by how much it turns down. */
    bool showsReduction() const;

    /** That amount now, in decibels from 0 up. In several bands it is that of the band that is turned down most. */
    float reduction() const;

    /** Switches the device off without a click or a change of latency. Null for devices
        without one, which use the engine's own switch. */
    DeviceParameter* bypassParameter() const;

    /** The device's texts as they are in the project, empty where it has its default. See dsp::DataInfo. */
    std::string dataText (std::size_t index) const;

    /** Undoable. Fails with what is wrong with the text and then changes nothing. */
    Status setDataText (std::size_t index, const std::string&, juce::UndoManager&);

    /** What is wrong with a text that is in the project, such as a file that has gone. */
    std::string dataError (std::size_t index) const;

    void waitUntilLoaded() const;

    bool takesNotes() const                                     { return device != nullptr && device->takesNotes(); }

    /** True for a note effect, which has its place before the instrument. */
    bool changesNotes() const                                   { return device != nullptr && device->changesNotes(); }

    /** Null for devices that don't play files. */
    const SampleLoader* sampleLoader() const                    { return loader.get(); }

    juce::String getName() const override;
    juce::String getPluginType() override                       { return xmlTypeName; }
    juce::String getSelectableDescription() override            { return getName(); }
    juce::String getVendor() override                           { return {}; }

    bool isSynth() override                                     { return device != nullptr && device->isInstrument(); }
    bool takesMidiInput() override                              { return takesNotes(); }
    bool producesAudioWhenNoAudioInput() override;
    bool noTail() override                                      { return getTailLength() <= 0.0; }
    double getTailLength() const override                       { return device != nullptr ? device->tailSeconds() : 0.0; }
    double getLatencySeconds() override                         { return latencySamples / sampleRate; }
    BusLayout getBusses() const override;
    void getChannelNames (juce::StringArray*, juce::StringArray*) override;
    int getNumOutputChannelsGivenInputs (int) override          { return 2; }

    void initialise (const te::PluginInitialisationInfo&) override;
    void initialiseWithoutStopping (const te::PluginInitialisationInfo&) override;
    void deinitialise() override {}
    void reset() override;
    void midiPanic() override                                   { reset(); }
    void applyToBuffer (const te::PluginRenderContext&) override;
    void restorePluginStateFromValueTree (const juce::ValueTree&) override;

private:
    const DeviceType* deviceType = nullptr;
    std::shared_ptr<dsp::Processor> device;             // shared with workers that prepare its texts
    std::vector<DeviceParameter*> parameterList;        // owned by the base class
    std::vector<float> appliedValues;                   // what the device was last given; NaN before the first time

    /** Held while the device is processing or being prepared. The audio thread only ever tries. */
    juce::SpinLock deviceLock;
    dsp::Rest rest;
    int heardTexts = 0;                                 // audio thread: how many the device had been given
    NoteInput noteInput;
    PlayedKeys keys;
    NoteOutlet noteOutlet;
    std::vector<dsp::NoteEvent> writtenNotes;           // room for what a note effect plays
    std::array<dsp::NoteEvent, NoteInput::maxEvents> chunkEvents;      // for processInChunks; too large to clear in every block
    bool wasBypassed = false, mustEndNotes = false;     // audio thread, for note effects
    std::atomic<NoteOutlet::To> notesGoTo { NoteOutlet::To::plugin };
    te::SafeSelectable<te::Plugin> nextPlugin;          // the one behind a note effect, if it isn't built in
    std::atomic<bool> sensesFingers { false };
    std::atomic<float> bendRange { NoteInput::Keyboard().bendRange };
    dsp::Handoff<std::vector<double>> chokeBeats;       // when another track cuts this one off, in song order
    te::tempo::Sequence::Position songPosition;
    double sampleRate = 44100;
    int maxBlockSize = 512;
    std::atomic<int> latencySamples { 0 };
    std::atomic<bool> resetRequested { false };

    /** An effect that was just added says nothing until its latency has gone by. Until then the sound passes, and is then blended over.
        So it is each time that it has been prepared again. Not where playing starts: there, every device works from the first sample. */
    int newFor = 0;                                     // samples since it was prepared; held by deviceLock
    juce::AudioBuffer<float> beforeDevice;
    bool joinsWhatPlays = false;                        // held by deviceLock
    bool isStillNew (bool isSongPlaying) const;
    void easeInput (juce::AudioBuffer<float>&, int start, int num) const;
    void blendIn (juce::AudioBuffer<float>&, int start, int num);

    /** Before it is prepared again while it plays, its sound is blended back to what comes in: for an instrument, silence. */
    enum class Leaving { no, blending, done };
    std::atomic<Leaving> leaving { Leaving::no };
    int leftFor = 0;                                    // audio thread: samples since it began to
    std::atomic<juce::uint32> lastHeard { 0 };          // when a block was last processed, in milliseconds
    void blendOut (juce::AudioBuffer<float>&, int start, int num);
    bool isPlaying() const;
    void prepareAgain();
    void timerCallback() override;

    std::atomic<bool> isSidechainRouted { false };      // otherwise a device listens to its own input
    std::unique_ptr<SampleLoader> loader;               // after the device, which it writes to

    std::unique_ptr<DataLoader> dataLoader;             // null for devices without texts
    std::unique_ptr<SongKey> songKey;                   // for devices that follow it

    void loadSample();
    void loadText (const juce::Identifier&);
    void readKeyboard();
    void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;
    void valueTreeParentChanged (juce::ValueTree&) override;
    void prepareDevice();
    void updateNextPlugin();
    void updateChokes();
    void fixedValueChanged();
    void applyParameters (bool includingFixed);
    std::size_t findChokes (const te::PluginRenderContext&, std::span<int> samples);
    void silenceDevice();
    bool isBypassed() const;

    /** Calls process (dsp::Block&, int firstSample) for parts that are no longer than the device was prepared for. */
    template <typename Process>
    void processInChunks (const te::PluginRenderContext&, dsp::Transport, std::span<const dsp::NoteEvent>, Process&&);
    std::span<const dsp::NoteEvent> runNoteEffect (const te::PluginRenderContext&, dsp::Transport, std::span<const dsp::NoteEvent>);
};
}
