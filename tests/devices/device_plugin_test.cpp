#include "EngineFixture.h"
#include "devices/DevicePlugin.h"
#include "model/Patterns.h"
#include <catch2/catch_approx.hpp>

using namespace daw;
using namespace daw::devices;
using Catch::Approx;
using dsp::NoteEvent;

namespace
{
constexpr auto beat = notation::ticksPerBeat;

/** An instrument that records what it is given. */
struct Recorder final : dsp::Processor
{
    struct Entry { NoteEvent event; double seconds; };
    static inline std::vector<Entry> entries;
    static inline std::vector<double> beats;
    static inline float level = 0;

    static constexpr dsp::ParameterInfo table[]
    {
        { "input", "Input", 0, 1, 0.5f },
        { "lookahead", "Lookahead", 0, 100, 0, dsp::Unit::milliseconds, dsp::Scale::linear, {}, {}, false }
    };

    double rate = 0, lookahead = 0;
    int latency = 0;

    std::string_view id() const override                                { return "recorder"; }
    std::string_view name() const override                              { return "Recorder"; }
    bool isInstrument() const override                                  { return true; }
    std::span<const dsp::ParameterInfo> parameters() const override     { return table; }
    void prepare (const dsp::Setup& s) override                         { rate = s.sampleRate; latency = (int) (lookahead * rate / 1000.0); }
    void reset() override                                               {}
    void setParameter (std::size_t i, float v) override                 { if (i == 0) level = v; else lookahead = v; }
    int latencySamples() const override                                 { return latency; }

    void process (dsp::Block& block) override
    {
        beats.push_back (block.transport.beatPosition);
        for (auto& e : block.events)
            entries.push_back ({ e, block.transport.beatPosition * 60.0 / block.transport.beatsPerMinute + e.sampleOffset / rate });
        for (int i = 0; i < block.numSamples; ++i) block.left[i] += level;
    }
};

struct Fixture : test::EngineFixture
{
    std::unique_ptr<Project> project;
    te::AudioTrack* track = nullptr;

    Fixture()
    {
        if (findType ("recorder") == nullptr)
            addType ({ "recorder", "Recorder", "Test", [] () -> std::unique_ptr<dsp::Processor> { return std::make_unique<Recorder>(); } });

        project = newProject();
        track = project->edit().insertNewAudioTrack (te::TrackInsertPoint::getEndOfTracks (project->edit()), nullptr).get();
        project->assignRef (track->state, Kind::track);
        Recorder::entries.clear();
    }

    DevicePlugin& add (const char* type)
    {
        auto plugin = project->edit().getPluginCache().createNewPlugin (DevicePlugin::createState (type));
        track->pluginList.insertPlugin (plugin, 0, nullptr);
        return dynamic_cast<DevicePlugin&> (*plugin);
    }

    std::vector<Recorder::Entry> heard (NoteEvent::Type type)
    {
        std::vector<Recorder::Entry> result;
        std::copy_if (Recorder::entries.begin(), Recorder::entries.end(), std::back_inserter (result), [=] (auto& e) { return e.event.type == type; });
        return result;
    }
};

struct Input
{
    NoteInput notes;
    te::MidiMessageArray midi;

    void add (juce::MidiMessage m, double seconds = 0)          { m.setTimeStamp (seconds); midi.addMidiMessage (m, seconds, {}); }

    std::vector<NoteEvent> read()
    {
        const auto events = notes.read (midi, { 1000, 0.5, 0, 100 });
        midi.clear();
        return { events.begin(), events.end() };
    }
};
}

TEST_CASE_METHOD (Fixture, "slides, pan and fine pitch reach built-in instruments", "[devices]")
{
    add ("recorder");
    auto pattern = patterns::create (*project, *track, "Bass", 4 * beat);
    notation::Note first { 0, 36, 2 * beat }, slide { beat, 43, beat / 2 }, last { 2 * beat, 38, beat };
    first.pan = -30; first.fine = 25;
    slide.slide = true;
    patterns::setNotes (*project, pattern, 1, { first, slide, last });
    patterns::place (*project, pattern, 0, 8 * beat);
    render (*project);

    const auto ons = heard (NoteEvent::Type::on), offs = heard (NoteEvent::Type::off), slides = heard (NoteEvent::Type::slide);
    REQUIRE (ons.size() == 4);
    CHECK (ons[0].event.pan == Approx (-0.3));
    CHECK (ons[0].event.pitch == Approx (36.25));
    CHECK (ons[1].event.pan == 0.0f);
    CHECK (ons[1].event.pitch == 38.0f);
    CHECK (ons[2].event.pitch == Approx (36.25));
    CHECK (ons[2].seconds == Approx (2.0).margin (0.001));

    REQUIRE (slides.size() == 2);
    CHECK (slides[0].event.noteId == ons[0].event.noteId);
    CHECK (slides[0].event.pitch == 43.0f);
    CHECK (slides[0].event.slideSeconds == Approx (0.25));
    CHECK (slides[0].seconds == Approx (0.5).margin (0.001));

    REQUIRE (offs.size() == 4);
    CHECK (offs[0].event.noteId == ons[0].event.noteId);
    CHECK (offs[0].seconds == Approx (1.0).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "device settings are saved and restored", "[devices]")
{
    auto& device = add ("utility");
    const auto find = [] (DevicePlugin& d, const char* id) { return dynamic_cast<DeviceParameter*> (d.getAutomatableParameterByID (id).get()); };
    find (device, "gain")->setParameter (-12.0f, juce::sendNotificationSync);
    find (device, "channels")->setParameter (3.0f, juce::sendNotificationSync);
    CHECK (find (device, "channels")->getLabelForValue (3.0f) == "Swap");
    project->edit().flushState();

    const auto loaded = openProject (*engine, juce::ValueTree::fromXml (project->edit().state.toXmlString()));
    auto* copy = dynamic_cast<DevicePlugin*> (loaded->devicesOn ({ Kind::track, 1 }).at (0));
    REQUIRE (copy != nullptr);
    CHECK (copy->getName() == "Utility");
    CHECK (find (*copy, "gain")->getCurrentValue() == -12.0f);
    CHECK (find (*copy, "channels")->getCurrentValue() == 3.0f);
    CHECK (find (*copy, "width")->getCurrentValue() == 100.0f);
}

TEST_CASE_METHOD (Fixture, "a device from a newer version keeps its settings", "[devices]")
{
    auto state = DevicePlugin::createState ("unheardOf");
    state.appendChild (juce::ValueTree ("DAW_VALUES", { { "magic", 4 } }), nullptr);
    auto plugin = project->edit().getPluginCache().createNewPlugin (state);
    REQUIRE (plugin != nullptr);
    track->pluginList.insertPlugin (plugin, 0, nullptr);
    render (*project);
    CHECK ((int) plugin->state.getChildWithName ("DAW_VALUES")["magic"] == 4);
    CHECK (plugin->getName().contains ("unheardOf"));
}

TEST_CASE_METHOD (Fixture, "settings that change latency are applied between blocks", "[devices]")
{
    auto& device = add ("recorder");
    device.baseClassInitialise ({ {}, 48000.0, 256 });
    CHECK (device.getLatencySeconds() == 0.0);
    device.getAutomatableParameterByID ("lookahead")->setParameter (10.0f, juce::sendNotificationSync);
    CHECK (device.getLatencySeconds() == Approx (0.01));
    device.baseClassDeinitialise();
}

TEST_CASE ("the catalog agrees with the devices", "[devices]")
{
    for (auto& type : catalog())
    {
        const auto device = type.create();
        CHECK (device->id() == type.id);
        CHECK (device->name() == type.name);
        CHECK (! type.description.empty());
        CHECK_FALSE ((device->changesNotes() && std::none_of (device->parameters().begin(), device->parameters().end(), [] (auto& p) { return p.id == bypassId; })));
    }
}

TEST_CASE_METHOD (Fixture, "blocks longer than prepared for are split", "[devices]")
{
    auto& device = add ("recorder");
    device.baseClassInitialise ({ {}, 1000.0, 100 });
    Recorder::beats.clear();

    te::MidiMessageArray midi;
    midi.addMidiMessage (juce::MidiMessage::noteOn (1, 60, 0.5f), 0.150, {});
    juce::AudioBuffer<float> audio (2, 250);
    audio.clear();
    device.applyToBuffer ({ &audio, juce::AudioChannelSet::stereo(), 0, 250, &midi, 0.0,
                            { te::TimePosition(), te::TimePosition::fromSeconds (0.25) }, true, false, false, false });
    device.baseClassDeinitialise();

    REQUIRE (Recorder::beats.size() == 3);
    CHECK (Recorder::beats[1] == Approx (0.2));                 // 120 bpm: 0.1 s is 0.2 beats
    REQUIRE (Recorder::entries.size() == 1);
    CHECK (Recorder::entries[0].event.sampleOffset == 50);
    CHECK (audio.getSample (0, 249) == 0.5f);
}

TEST_CASE ("overlapping notes at one pitch end with the last note-off", "[devices]")
{
    Input in;
    in.add (juce::MidiMessage::noteOn (1, 60, 0.5f), 0.00);
    in.add (juce::MidiMessage::noteOn (1, 60, 0.5f), 0.01);
    in.add (juce::MidiMessage::noteOff (1, 60), 0.02);
    in.add (juce::MidiMessage::noteOff (1, 60), 0.03);
    const auto events = in.read();
    REQUIRE (events.size() == 4);
    CHECK (events[1].type == NoteEvent::Type::off);
    CHECK (events[1].noteId == events[0].noteId);
    CHECK (events[3].noteId == events[2].noteId);
    CHECK (events[3].sampleOffset == 30);
}

TEST_CASE ("the sustain pedal holds released notes", "[devices]")
{
    Input in;
    in.add (juce::MidiMessage::controllerEvent (1, 64, 127));
    in.add (juce::MidiMessage::noteOn (1, 60, 0.5f));
    in.add (juce::MidiMessage::noteOff (1, 60));
    CHECK (in.read().size() == 1);
    in.add (juce::MidiMessage::controllerEvent (1, 64, 0), 0.05);
    const auto events = in.read();
    REQUIRE (events.size() == 1);
    CHECK (events[0].type == NoteEvent::Type::off);
}

TEST_CASE ("too many events in a block never leave a note hanging", "[devices]")
{
    Input in;
    for (int i = 0; i < 3000; ++i) in.add (juce::MidiMessage::noteOn (1, i % 128, 0.5f));
    CHECK (in.read().size() == NoteInput::maxEvents);
    const auto events = in.read();
    REQUIRE (events.size() == 1);
    CHECK (events[0].type == NoteEvent::Type::allOff);
}
