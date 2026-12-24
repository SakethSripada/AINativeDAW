#include "model/FingerChannels.h"
#include <catch2/catch_test_macros.hpp>

using namespace daw;

TEST_CASE ("notes for each finger get channels of their own", "[mpe]")
{
    const auto at = [] (double start, double length, int pitch) { return FingerChannels::Played { { .pitch = pitch }, start, start + length, 100 }; };
    std::vector<FingerChannels::Played> notes { at (0, 1, 60), at (0, 2, 64), at (1, 1, 67) };
    notes[1].note.fine = 50;
    notes[1].note.pan = -100;

    juce::MidiMessageSequence sequence;
    FingerChannels::addTo (sequence, notes);
    std::map<int, int> channels;                // by pitch
    std::map<int, int> wheels, pans;            // by channel, before the note

    for (auto* e : sequence)
    {
        const auto& m = e->message;
        if (m.isNoteOn()) channels[m.getNoteNumber()] = m.getChannel();
        if (m.isPitchWheel()) wheels[m.getChannel()] = m.getPitchWheelValue();
        if (m.isController() && m.getControllerNumber() == 10) pans[m.getChannel()] = m.getControllerValue();
    }

    CHECK (channels.size() == 3);
    CHECK (channels[60] != channels[64]);
    CHECK (channels[64] != channels[67]);
    for (auto& [pitch, channel] : channels) { CHECK (channel >= 2); CHECK (channel <= 16); }
    CHECK (wheels[channels[60]] == 8192);
    CHECK (wheels[channels[64]] == 8192 + 85);  // half a semitone of 48
    CHECK (pans[channels[64]] == 1);
    CHECK (pans[channels[60]] == 64);
}

TEST_CASE ("more notes than channels take the one that ends first", "[mpe]")
{
    std::vector<FingerChannels::Played> notes;
    for (int i = 0; i < 16; ++i) notes.push_back ({ { .pitch = 40 + i }, 0.0, i == 5 ? 1.0 : 4.0, 100 });
    juce::MidiMessageSequence sequence;
    FingerChannels::addTo (sequence, notes);
    std::map<int, int> channels;
    for (auto* e : sequence) if (e->message.isNoteOn()) channels[e->message.getNoteNumber()] = e->message.getChannel();
    CHECK (channels[55] == channels[45]);
}
