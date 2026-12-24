#pragma once

#include "ClapEvents.h"
#include "ClapParameter.h"

namespace daw::plugins::clap
{
/** A CLAP plugin as the engine sees any plugin. */
class ClapInstance final : public juce::AudioPluginInstance, public ClapParameter::Owner, private juce::Timer
{
public:
    ClapInstance (std::unique_ptr<ClapHost>, juce::PluginDescription);
    ~ClapInstance() override;

    const juce::String getName() const override             { return description.name; }
    void fillInPluginDescription (juce::PluginDescription& d) const override     { d = description; }

    void prepareToPlay (double sampleRate, int blockSize) override;
    void releaseResources() override;
    void reset() override;
    void setNonRealtime (bool) noexcept override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlockBypassed;

    bool isBusesLayoutSupported (const BusesLayout&) const override;
    double getTailLengthSeconds() const override;
    bool acceptsMidi() const override                       { return takesNotes; }
    bool producesMidi() const override                      { return givesNotes; }
    bool supportsMPE() const override                       { return (noteDialects & CLAP_NOTE_DIALECT_MIDI_MPE) != 0; }
    juce::AudioProcessorParameter* getBypassParameter() const override      { return bypass; }
    std::optional<juce::String> getNameForMidiNoteNumber (int note, int channel) override;

    bool hasEditor() const override;
    juce::AudioProcessorEditor* createEditor() override;

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int size) override;
    void refreshParameterList() override;

    // CLAP has no programs.
    int getNumPrograms() override                           { return 1; }
    int getCurrentProgram() override                        { return 0; }
    void setCurrentProgram (int) override                   {}
    const juce::String getProgramName (int) override        { return {}; }
    void changeProgramName (int, const juce::String&) override      {}

    ClapHost& clapHost() const                              { return *host; }

    /** False if the plugin could do nothing with the settings it got last. */
    bool hasTakenSettings() const                           { return ! hasRefusedSettings; }

private:
    const std::unique_ptr<ClapHost> host;
    const juce::PluginDescription description;
    std::vector<ClapParameter*> parameters;                 // owned by the tree of parameters
    std::unordered_map<clap_id, int> parameterPlaces;
    ClapParameter* bypass = nullptr;
    bool takesNotes = false, givesNotes = false, hasRefusedSettings = false;
    std::atomic<bool> hasOtherParameters { false };         // than those that were read
    std::uint32_t noteDialects = 0, preferredDialect = 0;
    std::atomic<double> tailSamples { 0 };

    // Set and read by the audio thread, or while it is kept out by the callback lock.
    bool isActivated = false, isProcessing = false;
    double rate = 0;
    int longestBlock = 0;
    std::int64_t steadyTime = 0;
    std::array<float, 16> bendRanges {};                    // semitones, as controllers have set them
    juce::MidiRPNDetector controllers;
    std::atomic<juce::uint32> lastBlock { 0 };              // when it was, in milliseconds
    EventList events;
    clap_output_events outgoing {};
    juce::MidiBuffer notesOut, missed;                      // missed: of a block that had to be left out
    int blockStart = 0;                                     // of the part that is processed, when a block is longer than announced

    struct Port { std::vector<float*> channels; clap_audio_buffer buffer {}; };
    std::vector<Port> inputPorts, outputPorts;
    std::vector<clap_audio_buffer> inputBuffers, outputBuffers;
    juce::AudioBuffer<float> inputCopy, unused;

    /** Which parameters the application changed since the plugin was told, a bit for each. */
    std::vector<std::atomic<std::uint32_t>> changed;

    /** What the plugin did to its parameters, on its way to the message thread. */
    struct Told { int index = 0; std::uint16_t type = 0; float position = 0; };
    std::vector<Told> told = std::vector<Told> (2048);
    juce::AbstractFifo toldPlaces { 2048 };

    static BusesProperties busesOf (const ClapHost&);
    void readParameters();
    void readValues();
    void preparePorts();
    void deactivate();
    void addChangedParameters();
    void addNotes (const juce::MidiBuffer&, int length);
    void addMidi (const juce::MidiMessage&, std::uint32_t time);
    void processPart (juce::AudioBuffer<float>&, const juce::MidiBuffer&, int length);
    clap_event_transport transportNow() const;
    bool isPlayed() const;
    void flush();
    void handleTold();

    static bool CLAP_ABI pushEvent (const clap_output_events*, const clap_event_header*);
    void parameterWasSet (int index) override;
    void timerCallback() override;
};
}
