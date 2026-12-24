#include "commands/SessionFixture.h"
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
struct Keys
{
    NoteInput notes;
    te::MidiMessageArray midi;

    void add (MidiMessage m, double seconds = 0)    { midi.addMidiMessage (std::move (m), seconds, {}); }
    void control (int channel, int number, int value)  { add (MidiMessage::controllerEvent (channel, number, value)); }

    /** What a keyboard sends to give its notes channels of their own, or to set how far it bends. */
    void parameter (int channel, int number, int value)
    {
        for (auto [controller, v] : { std::pair (101, 0), std::pair (100, number), std::pair (6, value), std::pair (38, 0) }) control (channel, controller, v);
    }

    std::vector<NoteEvent> read (int numSamples = 100)
    {
        const auto events = notes.read (midi, { 1000, 0.5, 0, numSamples, {}, numSamples });
        midi.clear();
        return { events.begin(), events.end() };
    }

    std::vector<NoteEvent> read (Type type)
    {
        auto events = read();
        std::erase_if (events, [=] (auto& e) { return e.type != type; });
        return events;
    }
};

struct Tones : test::SessionFixture
{
    DevicePlugin& device (int number)       { return dynamic_cast<DevicePlugin&> (*session.project().device (number)); }

    /** Plays MIDI straight into a device. */
    static std::vector<float> play (DevicePlugin& d, te::MidiMessageArray& midi, int numSamples)
    {
        juce::AudioBuffer<float> audio (2, numSamples);
        audio.clear();
        d.baseClassInitialise ({ {}, 48000.0, 512 });

        for (int start = 0; start < numSamples; start += 512)
        {
            te::MidiMessageArray block;
            const int length = std::min (512, numSamples - start);
            for (auto& m : midi)
                if (const double at = m.getTimeStamp() * 48000 - start; at >= 0 && at < length) block.addMidiMessage (m, at / 48000, {});

            d.applyToBuffer ({ &audio, juce::AudioChannelSet::stereo(), start, length, &block, 0.0,
                               { te::TimePosition::fromSamples (start, 48000), te::TimePosition::fromSamples (start + length, 48000) }, true, false, false, false });
        }

        d.baseClassDeinitialise();
        return { audio.getReadPointer (0), audio.getReadPointer (0) + numSamples };
    }
};
}

TEST_CASE ("a keyboard that senses fingers bends each note on its own", "[devices][mpe]")
{
    Keys keys;
    keys.parameter (1, 6, 15);
    keys.add (MidiMessage::pitchWheel (2, 8192 + 1024));        // before the note, as such keyboards do
    keys.add (MidiMessage::channelPressureChange (3, 127));
    keys.add (MidiMessage::noteOn (2, 60, 0.5f));
    keys.add (MidiMessage::noteOn (3, 64, 0.5f));
    keys.add (MidiMessage::pitchWheel (3, 8192 - 4096), 0.01);
    keys.control (2, 74, 127);
    keys.add (MidiMessage::pitchWheel (1, 16383), 0.02);
    keys.add (MidiMessage::channelPressureChange (1, 127), 0.02);
    keys.control (1, 1, 127);

    auto events = keys.read();
    REQUIRE (events.size() == 9);
    CHECK (events[0].type == Type::allOff);                     // the channels mean something else now
    CHECK (events[1].bendSemitones == Approx (6));
    CHECK (events[2].bendSemitones == 0.0f);
    CHECK (events[3].type == Type::pressure);
    CHECK (events[3].noteId == events[2].noteId);
    CHECK (events[3].value == 1.0f);
    CHECK (events[4].type == Type::noteBend);
    CHECK (events[4].noteId == events[2].noteId);
    CHECK (events[4].bendSemitones == Approx (-24));
    CHECK (events[5].type == Type::timbre);
    CHECK (events[5].noteId == events[1].noteId);
    CHECK (events[6].type == Type::pitchBend);
    CHECK (events[6].bendSemitones == Approx (2).margin (0.001));
    CHECK (events[7].type == Type::channelPressure);
    CHECK (events[8].type == Type::wheel);

    // The bend range is for all notes; a seek forgets the notes but not the keyboard.
    keys.notes.reset();
    keys.parameter (4, 0, 12);
    keys.add (MidiMessage::pitchWheel (2, 0));
    keys.add (MidiMessage::noteOn (2, 60, 0.5f));
    events = keys.read();
    REQUIRE (events.size() == 1);
    CHECK (events[0].bendSemitones == Approx (-12));

    // Back to an ordinary keyboard.
    keys.parameter (1, 6, 0);
    keys.add (MidiMessage::pitchWheel (2, 0));
    events = keys.read();
    REQUIRE (events.size() == 2);
    CHECK (events[1].type == Type::pitchBend);
    CHECK (events[1].bendSemitones == Approx (-2));
}

TEST_CASE ("an ordinary keyboard bends everything, by as much as was set", "[devices][mpe]")
{
    Keys keys;
    keys.add (MidiMessage::noteOn (2, 60, 0.5f));
    keys.add (MidiMessage::aftertouchChange (2, 60, 127));
    keys.add (MidiMessage::aftertouchChange (2, 61, 127));
    CHECK (keys.read (Type::pressure).size() == 1);

    for (auto [set, range] : { std::pair (2.0f, 2.0f), std::pair (12.0f, 12.0f) })
    {
        keys.notes.setKeyboard ({ false, set });
        keys.add (MidiMessage::pitchWheel (2, 0));
        const auto bends = keys.read (Type::pitchBend);
        REQUIRE (bends.size() == 1);
        CHECK (bends[0].bendSemitones == Approx (-range));
    }

    keys.notes.setKeyboard ({ true, 12 });
    keys.add (MidiMessage::pitchWheel (2, 0));
    keys.add (MidiMessage::noteOn (2, 60, 0.5f));
    const auto ons = keys.read (Type::on);
    REQUIRE (ons.size() == 1);
    CHECK (ons[0].bendSemitones == Approx (-48));

    keys.add (MidiMessage::noteOff (2, 60, 1.0f));
    CHECK (keys.read (Type::off).at (0).velocity == 1.0f);
}

TEST_CASE ("ten thousand random messages with seeks leave no note hanging", "[devices][mpe]")
{
    std::mt19937 random (3);
    const auto pick = [&] (int low, int high) { return std::uniform_int_distribution<int> (low, high) (random); };
    Keys keys;
    std::set<std::int32_t> sounding;

    const auto follow = [&]
    {
        for (auto& e : keys.read())
        {
            const bool isOfNote = e.type == Type::off || e.type == Type::noteBend || e.type == Type::pressure || e.type == Type::timbre || e.type == Type::slide;
            if (isOfNote) CHECK (sounding.contains (e.noteId));
            if (e.type == Type::on) CHECK (sounding.insert (e.noteId).second);
            if (e.type == Type::off) sounding.erase (e.noteId);
            if (e.type == Type::allOff) sounding.clear();
        }
    };

    for (int i = 0; i < 10000; ++i)
    {
        const int channel = pick (1, 16), key = pick (40, 60);

        switch (pick (0, 11))
        {
            case 0: case 1: case 2:     keys.add (MidiMessage::noteOn (channel, key, 0.7f)); break;
            case 3: case 4: case 5:     keys.add (MidiMessage::noteOff (channel, key)); break;
            case 6:                     keys.add (MidiMessage::pitchWheel (channel, pick (0, 16383))); break;
            case 7:                     keys.add (MidiMessage::channelPressureChange (channel, pick (0, 127))); break;
            case 8:                     keys.control (channel, pick (0, 119), pick (0, 127)); break;
            case 9:                     keys.control (channel, 64, pick (0, 127)); break;
            case 10:                    if (pick (0, 20) == 0) keys.parameter (1, 6, pick (0, 15)); break;
            case 11:                    if (pick (0, 20) == 0) keys.midi.isAllNotesOff = true; break;
        }

        if (pick (0, 5) == 0) follow();
    }

    // Lifting every finger and the pedals ends everything.
    for (int channel = 1; channel <= 16; ++channel) keys.control (channel, 64, 0);
    for (int repeat = 0; repeat < 300; ++repeat)
    {
        for (int channel = 1; channel <= 16; ++channel)
            for (int key = 40; key <= 60; ++key) if (repeat < 30) keys.add (MidiMessage::noteOff (channel, key));
        follow();
    }

    CHECK (sounding.empty());
}

TEST_CASE_METHOD (Tones, "two fingers that bend apart land on their pitches", "[devices][mpe]")
{
    run ("t = track.add('T'); s = device.add(t, 'wavetable'); device.set(s, 'mpe=on; osc1.table=Basic shapes; osc1.position=100')");
    auto& synth = device (1);

    te::MidiMessageArray midi;
    midi.addMidiMessage (MidiMessage::noteOn (2, 60, 0.8f), 0.0, {});
    midi.addMidiMessage (MidiMessage::noteOn (3, 67, 0.8f), 0.0, {});
    midi.addMidiMessage (MidiMessage::pitchWheel (2, 8192 - 512), 0.5, {});     // three semitones
    midi.addMidiMessage (MidiMessage::pitchWheel (3, 8192 + 512), 0.5, {});
    const auto audio = play (synth, midi, 48000 * 2);
    const auto later = std::span<const float> (audio).subspan (30000, 64000);

    for (double pitch : { 57.0, 70.0 })
        CHECK (std::abs (dsp::test::centsBetween (dsp::test::measureHz (later, 48000, dsp::pitchToHz (pitch)), dsp::pitchToHz (pitch))) < 0.1);
}

TEST_CASE_METHOD (Tones, "what kind of keyboard it is belongs to the device", "[devices][mpe]")
{
    run ("t = track.add('T'); device.add(t, 'bass808'); device.add(t, 'utility')");
    run ("device.set(d1, 'bendRange=12; mpe=on')");
    CHECK (contains (get ("d1"), " bendRange=12st mpe=on"));
    REQUIRE (session.undo());
    CHECK (! contains (get ("d1"), "bendRange"));
    CHECK (contains (errorFrom ("d2.mpe = on"), "only built-in devices that play notes"));
}
