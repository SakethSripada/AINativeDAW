#include "commands/SessionFixture.h"
#include "NoteDoubler.h"
#include "devices/Catalog.h"
#include "dsp/SampleTests.h"
#include <catch2/catch_approx.hpp>
#include <random>

using namespace daw;
using namespace daw::devices;
using Catch::Approx;
using dsp::NoteEvent;
using juce::MidiMessage;
using Type = NoteEvent::Type;

namespace
{
/** An instrument that remembers which notes sound. */
struct Listener final : dsp::Processor
{
    static inline std::vector<NoteEvent> events;
    static inline std::map<std::int32_t, float> sounding;       // pitch of each note
    static inline bool isOffline = false;

    std::string_view id() const override                                { return "listener"; }
    std::string_view name() const override                              { return "Listener"; }
    bool isInstrument() const override                                  { return true; }
    std::span<const dsp::ParameterInfo> parameters() const override     { return {}; }
    void prepare (const dsp::Setup& s) override                         { isOffline = s.isOffline; }
    void reset() override                                               { sounding.clear(); }
    void setParameter (std::size_t, float) override                     {}

    void process (dsp::Block& block) override
    {
        for (auto& e : block.events)
        {
            events.push_back (e);
            if (e.type == Type::on) sounding[e.noteId] = e.pitch;
            if (e.type == Type::off) sounding.erase (e.noteId);
            if (e.type == Type::allOff) sounding.clear();
        }
    }
};

struct Fixture : test::SessionFixture
{
    juce::AudioBuffer<float> audio { 2, 512 };
    te::MidiMessageArray midi;
    int position = 0;

    Fixture()
    {
        if (findType (test::NoteDoubler::typeId) == nullptr)
        {
            addType ({ test::NoteDoubler::typeId, "Note Doubler", "Test", [] () -> std::unique_ptr<dsp::Processor> { return std::make_unique<test::NoteDoubler>(); } });
            addType ({ "listener", "Listener", "Test", [] () -> std::unique_ptr<dsp::Processor> { return std::make_unique<Listener>(); } });
        }

        Listener::events.clear();
        Listener::sounding.clear();
        test::NoteProbe::events.clear();
    }

    DevicePlugin& device (int number)       { return dynamic_cast<DevicePlugin&> (*session.project().device (number)); }

    static std::vector<float> pitchesHeard()
    {
        std::vector<float> pitches;
        for (auto& e : Listener::events) if (e.type == Type::on) pitches.push_back (e.pitch);
        return pitches;
    }

    static std::multiset<float> sounding()
    {
        std::multiset<float> pitches;
        for (auto& [id, pitch] : Listener::sounding) pitches.insert (pitch);
        return pitches;
    }

    /** Sends the block's messages through some devices, one after the other. */
    void play (std::initializer_list<te::Plugin*> chain, int length = 512)
    {
        audio.clear();
        for (auto* plugin : chain)
            plugin->applyToBuffer ({ &audio, juce::AudioChannelSet::stereo(), 0, length, &midi, 0.0,
                                     { te::TimePosition::fromSamples (position, 48000), te::TimePosition::fromSamples (position + length, 48000) }, true, false, false, false });
        position += length;
    }

    void on (int key, double seconds = 0, int channel = 1)      { midi.addMidiMessage (MidiMessage::noteOn (channel, key, 0.7f), seconds, {}); }
    void off (int key, double seconds = 0, int channel = 1)     { midi.addMidiMessage (MidiMessage::noteOff (channel, key), seconds, {}); }

    static void start (std::initializer_list<te::Plugin*> chain)    { for (auto* p : chain) p->baseClassInitialise ({ {}, 48000.0, 512 }); }
    static void stop (std::initializer_list<te::Plugin*> chain)     { for (auto* p : chain) p->baseClassDeinitialise(); }
};

/** Follows ordinary MIDI. */
struct PlainNotes
{
    std::multiset<int> sounding;

    void read (const te::MidiMessageArray& midi)
    {
        if (midi.isAllNotesOff) sounding.clear();

        for (auto& m : midi)
        {
            if (m.isNoteOn()) sounding.insert (m.getNoteNumber());
            if (m.isNoteOff() && sounding.contains (m.getNoteNumber())) sounding.erase (sounding.find (m.getNoteNumber()));
        }
    }
};
}

TEST_CASE_METHOD (Fixture, "a note effect plays the instrument behind it", "[devices][noteeffect]")
{
    run ("t = track.add('T'); device.add(t, 'listener'); device.add(t, 'utility'); device.add(t, 'notedoubler'); clip.add(t, at=1, len=1bar, notes='1:1 3:1')");
    CHECK (get ("devices()").find ("d3 notedoubler") < get ("devices()").find ("d1 listener"));
    render (session.project());

    const auto pitches = pitchesHeard();
    REQUIRE (pitches.size() == 4);
    CHECK (pitches[1] == pitches[0] + 12);
    CHECK (Listener::sounding.empty());
    CHECK (std::count_if (Listener::events.begin(), Listener::events.end(), [] (auto& e) { return e.type == Type::off; }) == 4);

    // It changes nothing when it is off.
    run ("d3.active = off");
    Listener::events.clear();
    render (session.project());
    CHECK (pitchesHeard() == std::vector { pitches[0], pitches[0] });

    // Two of them, in the order of the chain.
    run ("d3.active = on; e = device.add(t1, 'notedoubler'); e.interval = 1");
    Listener::events.clear();
    render (session.project());
    const auto four = pitchesHeard();
    REQUIRE (four.size() == 8);
    CHECK (std::multiset (four.begin(), four.begin() + 4) == std::multiset { pitches[0], pitches[0] + 1, pitches[0] + 12, pitches[0] + 13 });
}

TEST_CASE_METHOD (Fixture, "devices are told when a file is made instead of sound", "[devices]")
{
    run ("t = track.add('T'); device.add(t, 'listener')");
    auto& instrument = device (1);
    start ({ &instrument });
    CHECK_FALSE (Listener::isOffline);
    stop ({ &instrument });

    const te::Edit::ScopedRenderStatus rendering (session.project().edit(), false);
    start ({ &instrument });
    CHECK (Listener::isOffline);
    stop ({ &instrument });
}

TEST_CASE_METHOD (Fixture, "note effects have their place before the instrument", "[devices][noteeffect]")
{
    run ("t = track.add('T'); device.add(t, 'listener'); device.add(t, 'utility'); device.add(t, 'notedoubler'); device.add(t, 'notedoubler')");
    const auto order = [&]
    {
        std::string result;
        for (auto* p : session.project().devicesOn ({ Kind::track, 1 })) result += std::to_string (Project::numberOf (p->state));
        return result;
    };

    CHECK (order() == "3412");
    run ("device.move(d4)");
    CHECK (order() == "4312");
    CHECK (contains (errorFrom ("device.move(d3, after=d1)"), "note effects come first"));
    CHECK (contains (errorFrom ("device.move(d1, after=d4)"), "note effects come first"));
    CHECK (contains (errorFrom ("device.add(t1, 'notedoubler', after=d2)"), "note effects come first"));
    CHECK (contains (errorFrom ("g = track.group('G', [t1]); device.add(g, 'notedoubler')"), "a note effect needs a track"));
    CHECK (contains (errorFrom ("device.add(master, 'notedoubler')"), "a note effect needs a track"));
    CHECK (order() == "4312");
    CHECK (contains (commands::help ("devices"), "(note effect"));
}

TEST_CASE_METHOD (Fixture, "a plugin behind a note effect gets ordinary MIDI", "[devices][noteeffect]")
{
    run ("t = track.add('T'); device.add(t, 'notedoubler'); clip.add(t, at=1, len=1bar, notes='1:1')");
    auto* track = session.project().track (1);
    track->pluginList.insertPlugin (session.project().edit().getPluginCache().createNewPlugin (test::NoteProbe::xmlTypeName, {}), 1, nullptr);
    render (session.project());

    REQUIRE (test::NoteProbe::events.size() == 2);
    CHECK (test::NoteProbe::events[1].pitch == test::NoteProbe::events[0].pitch + 12);
    CHECK (test::NoteProbe::events[1].seconds == Approx (0).margin (0.001));
}

TEST_CASE_METHOD (Fixture, "everything about a note passes through a note effect", "[devices][noteeffect]")
{
    run ("t = track.add('T'); device.add(t, 'listener'); e = device.add(t, 'notedoubler'); e.mpe = on");
    auto& effect = device (2);
    auto& instrument = device (1);
    start ({ &effect, &instrument });

    midi.addMidiMessage (MidiMessage::pitchWheel (2, 8192 + 1024), 0.0, {});
    on (60, 0.001, 2);
    midi.addMidiMessage (MidiMessage::controllerEvent (2, 74, 127), 0.002, {});
    midi.addMidiMessage (MidiMessage::controllerEvent (1, 1, 127), 0.003, {});
    midi.addMidiMessage (MidiMessage::controllerEvent (1, 22, 5), 0.003, {});
    play ({ &effect, &instrument });

    std::vector<NoteEvent> events;
    std::copy_if (Listener::events.begin(), Listener::events.end(), std::back_inserter (events), [] (auto& e) { return e.type != Type::allOff; });
    REQUIRE (events.size() == 5);
    CHECK (events[0].bendSemitones == Approx (6));
    CHECK (events[0].sampleOffset == 48);
    CHECK (events[0].velocity == Approx (0.7).margin (0.005));
    CHECK (events[1].pitch == 72.0f);
    CHECK (events[1].bendSemitones == Approx (6));
    CHECK (events[2].type == Type::timbre);
    CHECK (events[3].noteId == events[1].noteId);
    CHECK (events[3].value == 1.0f);
    CHECK (events[4].type == Type::wheel);
    CHECK (events[4].sampleOffset == 144);

    // A controller the effect knows nothing about goes on.
    CHECK (std::any_of (midi.begin(), midi.end(), [] (auto& m) { return m.isControllerOfType (22); }));
    stop ({ &effect, &instrument });
}

TEST_CASE_METHOD (Fixture, "switching a note effect off or taking it away ends its notes", "[devices][noteeffect]")
{
    run ("t = track.add('T'); device.add(t, 'listener'); device.add(t, 'notedoubler')");
    auto& effect = device (2);
    auto& instrument = device (1);
    start ({ &effect, &instrument });
    on (60);
    play ({ &effect, &instrument });
    CHECK (sounding() == std::multiset { 60.0f, 72.0f });

    midi.clear();
    effect.bypassParameter()->setParameter (1.0f, juce::sendNotificationSync);
    play ({ &effect, &instrument });
    CHECK (sounding().empty());

    midi.clear();
    on (64);
    play ({ &effect, &instrument });
    CHECK (sounding() == std::multiset { 64.0f });

    midi.clear();
    effect.bypassParameter()->setParameter (0.0f, juce::sendNotificationSync);
    play ({ &effect, &instrument });
    midi.clear();
    on (65);
    play ({ &effect, &instrument });
    CHECK (sounding() == std::multiset { 65.0f, 77.0f });

    // Now only the instrument is left.
    for (int i = 0; i < 2; ++i) { midi.clear(); play ({ &instrument }); }
    CHECK (sounding().empty());

    midi.clear();
    on (50);
    play ({ &instrument });
    CHECK (sounding() == std::multiset { 50.0f });
    stop ({ &effect, &instrument });
}

TEST_CASE_METHOD (Fixture, "ten thousand random notes with seeks and switches leave none hanging behind a note effect", "[devices][noteeffect]")
{
    run ("t = track.add('T'); device.add(t, 'listener'); e = device.add(t, 'notedoubler'); device.add(t, 'notedoubler'); device.set(e, 'interval=5; every=7ms')");
    auto& first = device (2);
    auto& second = device (3);
    auto& instrument = device (1);

    for (const bool isPlain : { false, true })
    {
        INFO ("ordinary MIDI " << isPlain);
        if (isPlain) run ("device.delete(d1)");
        std::mt19937 random (7);
        const auto pick = [&] (int low, int high) { return std::uniform_int_distribution<int> (low, high) (random); };
        std::set<int> held;
        PlainNotes plain;
        std::size_t most = 0;
        start ({ &first, &second });
        if (! isPlain) start ({ &instrument });

        const auto playOn = [&] (int length)
        {
            if (isPlain) play ({ &first, &second }, length);
            else         play ({ &first, &second, &instrument }, length);
            if (isPlain) plain.read (midi);
            most = std::max (most, isPlain ? plain.sounding.size() : Listener::sounding.size());
            midi.clear();
        };

        for (int events = 0; events < 10000;)
        {
            const int length = pick (1, 512), number = pick (0, 6);
            std::vector<double> times;
            for (int i = 0; i < number; ++i) times.push_back (pick (0, length - 1) / 48000.0);
            std::sort (times.begin(), times.end());

            // A seek: the engine says that everything ends, and what was held is not let go later.
            if (pick (0, 40) == 0) { midi.isAllNotesOff = true; held.clear(); }
            if (pick (0, 60) == 0) { first.reset(); second.reset(); held.clear(); }
            if (pick (0, 60) == 0) { first.bypassParameter()->setParameter ((float) pick (0, 1), juce::sendNotificationSync); }
            if (pick (0, 60) == 0) { second.bypassParameter()->setParameter ((float) pick (0, 1), juce::sendNotificationSync); }

            for (double time : times)
            {
                const int key = pick (40, 70);
                if (held.contains (key)) { held.erase (key); off (key, time); }
                else                     { held.insert (key); on (key, time); }
                ++events;
            }

            playOn (length);
        }

        CHECK (most > 20);
        for (int key : held) off (key);
        playOn (512);
        CHECK ((isPlain ? plain.sounding.size() : Listener::sounding.size()) == 0);
        stop ({ &first, &second });
        if (! isPlain) stop ({ &instrument });
    }
}

TEST_CASE_METHOD (Fixture, "a gate behind an instrument opens for as long as its notes are held", "[devices]")
{
    REQUIRE (session.run ("a = track.add('A')\ndevice.add(a, 'bass808')\ng = device.add(a, 'gate')\ng.trigger = 'Notes'\ng.release = 5\ng.hold = 0", {}));
    auto& bass = device (1);
    auto& gate = device (2);
    start ({ &bass, &gate });
    const auto level = [&] { return audio.getMagnitude (0, 512); };

    on (36);
    for (int i = 0; i < 20; ++i) { play ({ &bass, &gate }); midi.clear(); }
    CHECK (level() > 0.05f);

    // The 808 rings on after its key, and only the gate can end that.
    off (36);
    for (int i = 0; i < 20; ++i) { play ({ &bass, &gate }); midi.clear(); }
    CHECK (level() < 0.001f);
    stop ({ &bass, &gate });
}
