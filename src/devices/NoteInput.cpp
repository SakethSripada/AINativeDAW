#include "NoteInput.h"

namespace daw::devices
{
using dsp::NoteEvent;
using Type = NoteEvent::Type;

namespace
{
// What the standard for such keyboards says until they send something else.
constexpr float noteBendRange = 48, sharedBendRange = 2;

constexpr int modulationWheel = 1, sustainPedal = 64, timbreController = 74;
constexpr int bendRangeParameter = 0, noteChannelsParameter = 6;

constexpr bool isRegisteredParameter (int controller)
{
    return controller == 6 || controller == 38 || (controller >= 98 && controller <= 101);
}
}

void NoteInput::setKeyboard (const Keyboard& newKeyboard)
{
    if (newKeyboard == keyboard) return;
    keyboard = newKeyboard;
    hasOverflowed = true;                   // notes that sound belong to the old arrangement of channels
    setNoteChannels (keyboard.sensesFingers ? 15 : 0);
}

void NoteInput::setNoteChannels (int number)
{
    numNoteChannels = number;
    for (std::size_t c = 0; c < bendRanges.size(); ++c)
        bendRanges[c] = hasOwnNotes (c) ? noteBendRange : number > 0 && c == 0 ? sharedBendRange : keyboard.bendRange;
}

void NoteInput::reset()
{
    channels = {};
    count = numLinked = 0;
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
        // Half-way between two samples it is always the earlier one, whatever the times were rounded to.
        const auto sample = (int) std::lround ((message.getTimeStamp() + timing.offsetSeconds) * timing.sampleRate - 0.001);
        earliest = std::clamp (sample, earliest, std::max (earliest, timing.numSamples - 1));
        chokeUntil (earliest, chokes);

        if (notelink::isLink (message)) handleLink (message, earliest);
        else                            handle (message, earliest, timing);
    }

    chokeUntil (timing.numSamples, chokes);

    // The engine may hand over a block in parts, of which only the first has the marker.
    if (linked && (samplesSinceMarker += timing.numSamples) > std::max (timing.longestBlock, timing.numSamples))
    {
        linked = false;
        allOff (std::max (0, timing.numSamples - 1));
    }

    return { events.data(), count };
}

bool NoteInput::isRead (const juce::MidiMessage& m) const
{
    if (m.getChannel() < 1) return notelink::isLink (m);
    if (! m.isController()) return m.isNoteOnOrOff() || m.isPitchWheel() || m.isAftertouch() || m.isChannelPressure();

    const int number = m.getControllerNumber();
    return number == modulationWheel || number == sustainPedal || isRegisteredParameter (number) || m.isAllNotesOff() || m.isAllSoundOff()
             || (number >= expression::slideLengthHigh && number <= expression::fineUp)
             || (number == timbreController && hasOwnNotes ((std::size_t) m.getChannel() - 1));
}

void NoteInput::add (const NoteEvent& event)
{
    if (count < events.size()) events[count++] = event;
    else                       hasOverflowed = true;
}

/** Leaves room for notes, as a lost movement does no harm. */
void NoteInput::addForEachKey (Channel& channel, NoteEvent event)
{
    for (auto& key : channel.keys)
        if (key.noteId != 0 && count < events.size() * 3 / 4)
        {
            event.noteId = key.noteId;
            add (event);
        }
}

std::int32_t NoteInput::takeId()
{
    const auto id = nextId;
    nextId = nextId == std::numeric_limits<std::int32_t>::max() ? 1 : nextId + 1;
    return id;
}

//==============================================================================
void NoteInput::handle (const juce::MidiMessage& m, int sample, const Timing& timing)
{
    if (m.getChannel() < 1)
        return;

    // A note effect lets no notes past it, so it has just been taken away.
    if (linked && m.isNoteOnOrOff())
    {
        linked = false;
        allOff (sample);
    }

    const auto number = (std::size_t) m.getChannel() - 1;
    auto& channel = channels[number];

    if (m.isNoteOn())
    {
        noteOn (number, m.getNoteNumber(), m.getFloatVelocity(), sample);
    }
    else if (m.isNoteOff())
    {
        auto& key = channel.keys[(std::size_t) m.getNoteNumber()];
        if (key.presses == 0 || --key.presses > 0) return;
        if (channel.isPedalDown || (channels[0].isPedalDown && hasOwnNotes (number))) key.isSustained = true;
        else                                                                          release (key, sample, m.getFloatVelocity());
    }
    else if (m.isPitchWheel())
    {
        NoteEvent bend { hasOwnNotes (number) ? Type::noteBend : Type::pitchBend, sample };
        bend.bendSemitones = channel.bend = bendRanges[number] * (float) (m.getPitchWheelValue() - 8192) / 8192.0f;
        if (hasOwnNotes (number)) addForEachKey (channel, bend);
        else                      add (bend);
    }
    else if (m.isChannelPressure())
    {
        NoteEvent pressure { hasOwnNotes (number) ? Type::pressure : Type::channelPressure, sample };
        pressure.value = channel.pressure = (float) m.getChannelPressureValue() / 127.0f;
        if (hasOwnNotes (number)) addForEachKey (channel, pressure);
        else                      add (pressure);
    }
    else if (m.isAftertouch())
    {
        NoteEvent pressure { Type::pressure, sample, channel.keys[(std::size_t) m.getNoteNumber()].noteId };
        pressure.value = (float) m.getAfterTouchValue() / 127.0f;
        if (pressure.noteId != 0) add (pressure);
    }
    else if (m.isAllNotesOff() || m.isAllSoundOff())
    {
        allOff (sample);
    }
    else if (m.isController())
    {
        controller (number, m.getControllerNumber(), m.getControllerValue(), sample, timing);
    }
}

void NoteInput::noteOn (std::size_t number, int pitch, float velocity, int sample)
{
    auto& channel = channels[number];
    auto& key = channel.keys[(std::size_t) pitch];
    release (key, sample);

    NoteEvent on { Type::on, sample, takeId(), (float) pitch + (float) channel.fine / 100.0f, velocity, (float) channel.pan / 100.0f };
    if (hasOwnNotes (number)) on.bendSemitones = channel.bend;
    add (on);

    key.noteId = channel.lastNoteId = on.noteId;
    key.presses = (std::uint8_t) std::min (255, key.presses + 1);
    channel.lastPitch = pitch;
    channel.pan = channel.fine = 0;

    if (hasOwnNotes (number))
        for (auto [type, value] : { std::pair (Type::pressure, channel.pressure), std::pair (Type::timbre, channel.timbre) })
            if (value > 0)
            {
                NoteEvent start { type, sample, on.noteId };
                start.value = value;
                add (start);
            }
}

void NoteInput::release (Key& key, int sample, float velocity)
{
    if (key.noteId != 0) add ({ Type::off, sample, key.noteId, 60, velocity });
    key.noteId = 0;
    key.isSustained = false;
}

void NoteInput::controller (std::size_t number, int controllerNumber, int value, int sample, const Timing& timing)
{
    auto& channel = channels[number];

    if (isRegisteredParameter (controllerNumber))
    {
        if (const auto parameter = registeredParameters.tryParse ((int) number + 1, controllerNumber, value))
            registeredParameter (*parameter, sample);

        return;
    }

    switch (controllerNumber)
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
                NoteEvent slide { Type::slide, sample, channel.lastNoteId, (float) value };
                slide.slideSeconds = (float) ((channel.slideHigh * 128 + channel.slideLow) * timing.secondsPerBeat / expression::slideUnitsPerBeat);
                add (slide);
            }
            break;

        case sustainPedal:
            channel.isPedalDown = value >= 64;
            if (channel.isPedalDown) break;

            for (std::size_t c = 0; c < channels.size(); ++c)
                if (c == number || (number == 0 && hasOwnNotes (c)))
                    for (auto& key : channels[c].keys)
                        if (key.isSustained) release (key, sample);
            break;

        case modulationWheel:
        {
            NoteEvent wheel { Type::wheel, sample };
            wheel.value = (float) value / 127.0f;
            add (wheel);
            break;
        }

        case timbreController:
            if (hasOwnNotes (number))
            {
                NoteEvent timbre { Type::timbre, sample };
                timbre.value = channel.timbre = (float) value / 127.0f;
                addForEachKey (channel, timbre);
            }
            break;

        default:
            break;
    }
}

void NoteInput::registeredParameter (const juce::MidiRPNMessage& m, int sample)
{
    if (m.isNRPN) return;
    const int whole = m.is14BitValue ? m.value >> 7 : m.value;

    if (m.parameterNumber == noteChannelsParameter && m.channel == 1)
    {
        if (std::min (whole, 15) == numNoteChannels) return;
        allOff (sample);
        setNoteChannels (std::min (whole, 15));
    }
    else if (m.parameterNumber == bendRangeParameter)
    {
        const auto range = (float) whole + (m.is14BitValue ? (float) (m.value & 127) / 100.0f : 0.0f);
        const auto number = (std::size_t) m.channel - 1;

        for (std::size_t c = 0; c < bendRanges.size(); ++c)
            if (c == number || (hasOwnNotes (number) && hasOwnNotes (c))) bendRanges[c] = range;
    }
}

//==============================================================================
void NoteInput::handleLink (const juce::MidiMessage& m, int sample)
{
    NoteEvent event;

    if (link.read (m, event))
    {
        event.sampleOffset = sample;
        handleLinked (event);
        return;
    }

    if (m.getRawData()[2] == (juce::uint8) notelink::Field::marker)
    {
        if (! std::exchange (linked, true)) allOff (sample);
        samplesSinceMarker = 0;
    }
}

/** Gives notes numbers of this device's own, so that those an effect here starts can't be mixed up
    with those that one before it started. */
void NoteInput::handleLinked (NoteEvent event)
{
    const auto known = std::span (linkedNotes).first (numLinked);
    const auto found = std::find_if (known.begin(), known.end(), [&] (auto& n) { return n.sentId == event.noteId; });

    switch (event.type)
    {
        case Type::on:
            if (found != known.end() || numLinked == linkedNotes.size()) return;
            linkedNotes[numLinked++] = { event.noteId, takeId() };
            event.noteId = linkedNotes[numLinked - 1].noteId;
            break;

        case Type::allOff:
            return allOff (event.sampleOffset);

        case Type::off:
        case Type::slide:
        case Type::noteBend:
        case Type::pressure:
        case Type::timbre:
            if (found == known.end()) return;
            event.noteId = found->noteId;
            if (event.type == Type::off) *found = linkedNotes[--numLinked];
            break;

        case Type::pitchBend:
        case Type::channelPressure:
        case Type::wheel:
            break;
    }

    add (event);
}

void NoteInput::chokeUntil (int sample, std::span<const int>& chokes)
{
    for (; ! chokes.empty() && chokes.front() <= sample; chokes = chokes.subspan (1))
        allOff (chokes.front());
}

void NoteInput::allOff (int sample)
{
    add ({ Type::allOff, sample });
    channels = {};
    numLinked = 0;
}
}
