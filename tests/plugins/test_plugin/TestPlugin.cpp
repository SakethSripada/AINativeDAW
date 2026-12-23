#include <juce_audio_processors/juce_audio_processors.h>

/** A plugin with the habits that make real ones hard to control: text it can't read back,
    a unit that changes with the value, and two parameters with one name. */
class TestPlugin final : public juce::AudioProcessor
{
public:
    TestPlugin() : AudioProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo())
                                                    .withOutput ("Output", juce::AudioChannelSet::stereo()))
    {
        const auto decibels = juce::AudioParameterFloatAttributes().withLabel ("dB");
        const auto frequency = juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return v < 1000 ? juce::String (v, 1) + " Hz" : juce::String (v / 1000, 2) + " kHz"; })
            .withValueFromStringFunction ([] (const juce::String&) { return 20.0f; });

        addParameter (gain = new juce::AudioParameterFloat ({ "gain", 1 }, "Gain", { -60.0f, 12.0f }, 0.0f, decibels));
        addParameter (new juce::AudioParameterFloat ({ "cutoff", 1 }, "Cutoff", juce::NormalisableRange (20.0f, 20000.0f, 0.0f, 0.25f), 1000.0f, frequency));
        addParameter (new juce::AudioParameterChoice ({ "mode", 1 }, "Mode", { "Clean", "Warm", "Dirty" }, 0));
        addParameter (new juce::AudioParameterFloat ({ "levelA", 1 }, "Level", 0.0f, 1.0f, 0.5f));
        addParameter (new juce::AudioParameterFloat ({ "levelB", 1 }, "Level", 0.0f, 1.0f, 0.5f));
    }

    const juce::String getName() const override                 { return "Test Plugin"; }
    void prepareToPlay (double, int) override                   {}
    void releaseResources() override                            {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { b.applyGain (juce::Decibels::decibelsToGain (gain->get())); }
    bool hasEditor() const override                             { return true; }
    juce::AudioProcessorEditor* createEditor() override         { return new Editor (*this); }
    double getTailLengthSeconds() const override                { return 0; }
    bool acceptsMidi() const override                           { return false; }
    bool producesMidi() const override                          { return false; }
    int getNumPrograms() override                               { return 1; }
    int getCurrentProgram() override                            { return 0; }
    void setCurrentProgram (int) override                       {}
    const juce::String getProgramName (int) override            { return {}; }
    void changeProgramName (int, const juce::String&) override  {}

    void getStateInformation (juce::MemoryBlock& data) override
    {
        juce::MemoryOutputStream stream (data, false);
        for (auto* p : getParameters()) stream.writeFloat (p->getValue());
    }

    void setStateInformation (const void* data, int size) override
    {
        juce::MemoryInputStream stream (data, (std::size_t) size, false);
        for (auto* p : getParameters())
            if (! stream.isExhausted()) p->setValueNotifyingHost (stream.readFloat());
    }

private:
    struct Editor final : juce::AudioProcessorEditor
    {
        explicit Editor (TestPlugin& p) : AudioProcessorEditor (p)      { setSize (320, 160); }
        void paint (juce::Graphics& g) override                         { g.fillAll (juce::Colours::darkslateblue); }
    };

    juce::AudioParameterFloat* gain = nullptr;
};

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()        { return new TestPlugin(); }
