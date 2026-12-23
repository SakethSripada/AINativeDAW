#include "NoteInput.h"

namespace daw::devices
{
using dsp::NoteEvent;
constexpr float bendRangeSemitones = 2.0f;

void NoteInput::reset()
{
    channels = {};
    count = 0;
    hasOverflowed = false;
}

std::span<const NoteEvent> NoteInput::read (const tracktion::engine::MidiMessageArray& messages, const Timing& timing)
{
    count = 0;

    // Dropped events may have included note-offs.
    if (messages.isAllNotesOff || std::exchange (hasOverflowed, false))
        allOff (0);

    int earliest = 0;
    auto chokes = timing.chokes;

    for (auto& message : messages)
    {
        const auto sample = (int) std::lround ((message.getTimeStamp() + timing.offsetSeconds) * timing.sampleRate);
        earliest = std::clamp (sample, earliest, std::max (earliest, timing.numSamples - 1));
        chokeUntil (earliest, chokes);
        handle (message, earliest, timing);
    }

    chokeUntil (timing.numSamples, chokes);

    return { events.data(), count };
}

void NoteInput::add (const NoteEvent& event)
{
    if (count < events.size()) events[count++] = event;
    else                       hasOverflowed = true;
}

void NoteInput::handle (const juce::MidiMessage& m, int sample, const Timing& timing)
{
    if (m.getChannel() < 1)
        return;

    auto& channel = channels[(std::size_t) m.getChannel() - 1];

    if (m.isNoteOn())
    {
        noteOn (channel, m.getNoteNumber(), m.getFloatVelocity(), sample);
    }
    else if (m.isNoteOff())
    {
        auto& key = channel.keys[(std::size_t) m.getNoteNumber()];
        if (key.presses == 0 || --key.presses > 0) return;
        if (channel.isPedalDown) key.isSustained = true;
        else                     release (key, sample);
    }
    else if (m.isPitchWheel())
    {
        NoteEvent bend { NoteEvent::Type::pitchBend, sample };
        bend.bendSemitones = bendRangeSemitones * (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
        add (bend);
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        allOff (sample);
    }
    else if (m.isController())
    {
        controller (channel, m.getControllerNumber(), m.getControllerValue(), sample, timing);
    }
}

void NoteInput::noteOn (Channel& channel, int pitch, float velocity, int sample)
{
    auto& key = channel.keys[(std::size_t) pitch];
    release (key, sample);

    NoteEvent on { NoteEvent::Type::on, sample, nextId, (float) pitch + (float) channel.fine / 100.0f, velocity, (float) channel.pan / 100.0f };
    add (on);

    key.noteId = channel.lastNoteId = nextId;
    key.presses = (std::uint8_t) std::min (255, key.presses + 1);
    channel.lastPitch = pitch;
    channel.pan = channel.fine = 0;
    nextId = nextId == std::numeric_limits<std::int32_t>::max() ? 1 : nextId + 1;
}

void NoteInput::release (Key& key, int sample)
{
    if (key.noteId != 0) add ({ NoteEvent::Type::off, sample, key.noteId });
    key.noteId = 0;
    key.isSustained = false;
}

void NoteInput::controller (Channel& channel, int number, int value, int sample, const Timing& timing)
{
    constexpr int sustainPedal = 64;

    switch (number)
    {
        case expression::slideLengthHigh:   channel.slideHigh = value; break;
        case expression::slideLengthLow:    channel.slideLow = value; break;
        case expression::panLeft:           channel.pan = -value; break;
        case expression::panRight:          channel.pan = value; break;
        case expression::fineDown:          channel.fine = -value; break;
        case expression::fineUp:            channel.fine = value; break;

        case expression::slideTo:
            if (channel.lastPitch >= 0 && channel.keys[(std::size_t) channel.lastPitch].noteId == channel.lastNoteId)
            {
                NoteEvent slide { NoteEvent::Type::slide, sample, channel.lastNoteId, (float) value };
                slide.slideSeconds = (float) ((channel.slideHigh * 128 + channel.slideLow) * timing.secondsPerBeat / expression::slideUnitsPerBeat);
                add (slide);
            }
            break;

        case sustainPedal:
            channel.isPedalDown = value >= 64;
            if (! channel.isPedalDown)
                for (auto& key : channel.keys)
                    if (key.isSustained) release (key, sample);
            break;

        default:
            break;
    }
}

void NoteInput::chokeUntil (int sample, std::span<const int>& chokes)
{
    for (; ! chokes.empty() && chokes.front() <= sample; chokes = chokes.subspan (1))
        allOff (chokes.front());
}

void NoteInput::allOff (int sample)
{
    add ({ NoteEvent::Type::allOff, sample });
    channels = {};
}
}
