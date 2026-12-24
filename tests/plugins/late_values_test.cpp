#include "EngineFixture.h"
#include "commands/PluginCommands.h"
#include "commands/Session.h"
#include "engine/ProjectFile.h"
#include "plugins/PluginLibrary.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using Catch::Approx;

namespace
{
/** A plugin in which sound and settings live apart, as in most VST3 and LV2 plugins: a new value waits until
    the next block of sound, and so do restored settings. What is saved is what the sound has. */
class LatePlugin final : public juce::AudioPluginInstance
{
public:
    LatePlugin() : AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo()))
    {
        auto p = std::make_unique<Knob>();
        knob = p.get();
        addHostedParameter (std::move (p));
    }

    static juce::PluginDescription describe()
    {
        juce::PluginDescription d;
        d.name = "Late";
        d.manufacturerName = "Test Company";
        d.pluginFormatName = "VST3";
        d.fileOrIdentifier = "/nowhere/Late.vst3";
        d.uniqueId = d.deprecatedUid = 4711;
        return d;
    }

    void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer&) override
    {
        if (hasArrived.exchange (false)) heard = arrived;
        if (knob->isNew.exchange (false)) heard = knob->value;
        audio.applyGain (heard);
    }

    void getStateInformation (juce::MemoryBlock& data) override             { const float v = heard; data.replaceAll (&v, sizeof (v)); }
    void setStateInformation (const void* data, int) override               { float v = 0; std::memcpy (&v, data, sizeof (v)); arrived = v; hasArrived = true; knob->value = v; }

    const juce::String getName() const override                             { return "Late"; }
    void fillInPluginDescription (juce::PluginDescription& d) const override { d = describe(); }
    void prepareToPlay (double, int) override {}
    void releaseResources() override {}
    double getTailLengthSeconds() const override                            { return 0; }
    bool acceptsMidi() const override                                       { return false; }
    bool producesMidi() const override                                      { return false; }
    bool hasEditor() const override                                         { return false; }
    juce::AudioProcessorEditor* createEditor() override                     { return nullptr; }
    int getNumPrograms() override                                           { return 1; }
    int getCurrentProgram() override                                        { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override                        { return {}; }
    void changeProgramName (int, const juce::String&) override {}

private:
    struct Knob final : juce::HostedAudioProcessorParameter
    {
        float getValue() const override                                     { return value; }
        void setValue (float v) override                                    { value = v; isNew = true; }
        float getDefaultValue() const override                              { return 1; }
        juce::String getName (int) const override                           { return "Amount"; }
        juce::String getLabel() const override                              { return {}; }
        float getValueForText (const juce::String& t) const override        { return t.getFloatValue(); }
        juce::String getParameterID() const override                        { return "amount"; }
        std::atomic<float> value { 1 };
        std::atomic<bool> isNew { false };
    };

    Knob* knob = nullptr;
    float heard = 1, arrived = 1;
    std::atomic<bool> hasArrived { false };
};

struct Fixture : test::EngineFixture
{
    commands::Session session { newProject() };

    Fixture()
    {
        plugins::PluginLibrary::of (*engine).forgetAll();
        auto& manager = engine->getPluginManager();
        manager.knownPluginList.addType (LatePlugin::describe());
        manager.createPluginInstance = [] (const juce::PluginDescription&, double, int, juce::String&) { return std::make_unique<LatePlugin>(); };
        run ("k = track.add('Keys'); device.add(k, 'Late')");
    }

    void run (const std::string& script)
    {
        const auto outcome = session.run (script, {});
        if (! outcome) FAIL (outcome.error().message);
    }

    static float savedIn (const Project& project)
    {
        juce::MemoryBlock state;
        state.fromBase64Encoding (project.device (1)->state[te::IDs::state].toString());
        float v = -1;
        state.copyTo (&v, 0, sizeof (v));
        return v;
    }
};
}

TEST_CASE_METHOD (Fixture, "a value set while nothing plays is in the saved song", "[plugins]")
{
    run ("d1.Amount = '@0.25'");
    session.project().edit().flushState();
    CHECK (savedIn (session.project()) == Approx (0.25f));
}

TEST_CASE_METHOD (Fixture, "a song that is opened and saved without playing keeps its plugins' settings", "[plugins]")
{
    run ("d1.Amount = '@0.25'");
    juce::TemporaryFile file (projectfile::extension);
    REQUIRE (projectfile::save (session.project(), file.getFile()));

    auto opened = projectfile::open (*engine, file.getFile());
    REQUIRE (opened);
    (*opened)->edit().flushState();
    CHECK (savedIn (**opened) == Approx (0.25f));
}

TEST_CASE_METHOD (Fixture, "undo of a plugin's settings isn't overtaken by a value that still waits", "[plugins]")
{
    auto& plugin = dynamic_cast<te::ExternalPlugin&> (*session.project().device (1));
    const float before = 0.5f, after = 0.75f;
    REQUIRE (session.apply ("Change Late", "user", [&] (commands::Transaction& t) -> Status
    {
        commands::recordPluginSettings (t, { Kind::device, 1 }, { &before, sizeof (before) }, { &after, sizeof (after) });
        return Ok {};
    }));

    // Changed by automation or a modulator a moment ago, and not heard yet.
    plugin.getAutomatableParameterByID ("amount")->setParameter (0.1f, juce::sendNotificationSync);
    REQUIRE (session.undo());
    juce::MemoryBlock settings = commands::settingsOf (plugin);
    float now = 0;
    settings.copyTo (&now, 0, sizeof (now));
    CHECK (now == Approx (0.5f));
}
