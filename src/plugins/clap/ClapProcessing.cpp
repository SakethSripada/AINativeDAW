#include "ClapEditor.h"
#include "ClapInstance.h"

namespace daw::plugins::clap
{
//==============================================================================
void ClapInstance::processPart (juce::AudioBuffer<float>& audio, const juce::MidiBuffer& midi, int length)
{
    events.clear();
    addChangedParameters();
    if (takesNotes) addNotes (midi, length);

    // Few plugins may write into the channels they read, so what comes in is copied.
    int copied = 0;
    for (std::size_t port = 0; port < inputPorts.size(); ++port)
    {
        auto* bus = getBus (true, (int) port);
        for (std::size_t c = 0; c < inputPorts[port].channels.size(); ++c, ++copied)
        {
            const int place = bus != nullptr && bus->isEnabled() ? getChannelIndexInProcessBlockBuffer (true, (int) port, (int) c) : audio.getNumChannels();
            if (place < audio.getNumChannels()) inputCopy.copyFrom (copied, 0, audio, place, blockStart, length);
            else                                inputCopy.clear (copied, 0, length);
            inputPorts[port].channels[c] = inputCopy.getWritePointer (copied);
        }
    }

    for (std::size_t port = 0; port < outputPorts.size(); ++port)
    {
        auto* bus = getBus (false, (int) port);
        for (std::size_t c = 0; c < outputPorts[port].channels.size(); ++c)
        {
            const int place = bus != nullptr && bus->isEnabled() ? getChannelIndexInProcessBlockBuffer (false, (int) port, (int) c) : audio.getNumChannels();
            outputPorts[port].channels[c] = place < audio.getNumChannels() ? audio.getWritePointer (place, blockStart) : unused.getWritePointer ((int) c);
        }
    }

    for (auto& b : outputBuffers) b.constant_mask = 0;

    const auto transport = transportNow();
    clap_process process {};
    process.steady_time = steadyTime;
    process.frames_count = (std::uint32_t) length;
    process.transport = &transport;
    process.audio_inputs = inputBuffers.data();
    process.audio_outputs = outputBuffers.data();
    process.audio_inputs_count = (std::uint32_t) inputBuffers.size();
    process.audio_outputs_count = (std::uint32_t) outputBuffers.size();
    process.in_events = events.list();
    process.out_events = &outgoing;

    const auto status = host->plugin()->process (host->plugin(), &process);
    steadyTime += length;

    // What a plugin leaves in the channels after a failure must not be heard.
    if (status == CLAP_PROCESS_ERROR)
        for (int c = 0; c < audio.getNumChannels(); ++c) audio.clear (c, blockStart, length);
}

void ClapInstance::addNotes (const juce::MidiBuffer& midi, int length)
{
    for (const auto entry : missed) addMidi (entry.getMessage(), 0);
    missed.clear();

    for (const auto entry : midi)
        if (entry.samplePosition >= blockStart && entry.samplePosition < blockStart + length)
            addMidi (entry.getMessage(), (std::uint32_t) (entry.samplePosition - blockStart));
}

void ClapInstance::addMidi (const juce::MidiMessage& m, std::uint32_t time)
{
    const bool takesClap = (noteDialects & CLAP_NOTE_DIALECT_CLAP) != 0;
    const bool takesMidi = (noteDialects & (CLAP_NOTE_DIALECT_MIDI | CLAP_NOTE_DIALECT_MIDI_MPE)) != 0;
    const auto channel = (std::int16_t) (m.getChannel() - 1);

    // Notes in the way the plugin likes best. Mixing both for one note would leave it hanging.
    if (m.isNoteOnOrOff() && takesClap && (preferredDialect == CLAP_NOTE_DIALECT_CLAP || ! takesMidi))
        return events.add (clap_event_note { {}, -1, 0, channel, (std::int16_t) m.getNoteNumber(), m.getFloatVelocity() }, m.isNoteOn() ? CLAP_EVENT_NOTE_ON : CLAP_EVENT_NOTE_OFF, time);

    if (takesMidi && m.getRawDataSize() <= 3)
    {
        clap_event_midi event { {}, 0, {} };
        std::copy_n (m.getRawData(), m.getRawDataSize(), event.data);
        return events.add (event, CLAP_EVENT_MIDI, time);
    }

    if (! takesClap) return;

    // A keyboard, or our own notes for each finger, says first how far the wheels reach.
    if (m.isController())
        if (const auto set = controllers.tryParse (m.getChannel(), m.getControllerNumber(), m.getControllerValue()); set && ! set->isNRPN)
        {
            if (set->parameterNumber == 0) bendRanges[(std::size_t) channel] = (float) (set->is14BitValue ? set->value >> 7 : set->value);
            if (set->parameterNumber == juce::MPEMessages::zoneLayoutMessagesRpnNumber && channel == 0) std::fill (bendRanges.begin() + 1, bendRanges.end(), 48.0f);
        }

    const auto express = [&] (clap_note_expression what, std::int16_t key, double value) { events.add (clap_event_note_expression { {}, what, -1, 0, channel, key, value }, CLAP_EVENT_NOTE_EXPRESSION, time); };

    if (m.isPitchWheel())               express (CLAP_NOTE_EXPRESSION_TUNING, -1, (m.getPitchWheelValue() - 8192) / 8192.0 * bendRanges[(std::size_t) channel]);
    else if (m.isChannelPressure())     express (CLAP_NOTE_EXPRESSION_PRESSURE, -1, m.getChannelPressureValue() / 127.0);
    else if (m.isAftertouch())          express (CLAP_NOTE_EXPRESSION_PRESSURE, (std::int16_t) m.getNoteNumber(), m.getAfterTouchValue() / 127.0);
    else if (m.isController() && m.getControllerNumber() == 74) express (CLAP_NOTE_EXPRESSION_BRIGHTNESS, -1, m.getControllerValue() / 127.0);
    else if (m.isAllNotesOff() || m.isAllSoundOff())            events.add (clap_event_note { {}, -1, -1, -1, -1, 0 }, m.isAllSoundOff() ? CLAP_EVENT_NOTE_CHOKE : CLAP_EVENT_NOTE_OFF, time);
}

clap_event_transport ClapInstance::transportNow() const
{
    clap_event_transport t {};
    t.header = { sizeof (t), 0, CLAP_CORE_EVENT_SPACE_ID, CLAP_EVENT_TRANSPORT, 0 };
    auto* playHead = getPlayHead();
    const auto position = playHead != nullptr ? playHead->getPosition() : juce::Optional<juce::AudioPlayHead::PositionInfo>();
    if (! position) return t;

    const auto toBeats = [] (double beats) { return (clap_beattime) std::llround (beats * (double) CLAP_BEATTIME_FACTOR); };
    const auto add = [&] (clap_transport_flags flag) { t.flags |= (std::uint32_t) flag; };
    if (position->getIsPlaying())   add (CLAP_TRANSPORT_IS_PLAYING);
    if (position->getIsRecording()) add (CLAP_TRANSPORT_IS_RECORDING);
    const double passed = rate > 0 ? blockStart / rate : 0.0;       // since the block began
    const auto tempo = position->getBpm();

    if (tempo)
    {
        add (CLAP_TRANSPORT_HAS_TEMPO);
        t.tempo = *tempo;
    }

    if (const auto beats = position->getPpqPosition())
    {
        add (CLAP_TRANSPORT_HAS_BEATS_TIMELINE);
        t.song_pos_beats = toBeats (*beats + passed * tempo.orFallback (120.0) / 60.0);
        const double bar = position->getPpqPositionOfLastBarStart().orFallback (0.0);
        t.bar_start = toBeats (bar);

        if (const auto count = position->getBarCount())     t.bar_number = (std::int32_t) *count;
        else if (const auto meter = position->getTimeSignature(); meter && meter->numerator > 0) t.bar_number = (std::int32_t) std::llround (bar / (meter->numerator * 4.0 / meter->denominator));
    }

    if (const auto seconds = position->getTimeInSeconds())
    {
        add (CLAP_TRANSPORT_HAS_SECONDS_TIMELINE);
        t.song_pos_seconds = (clap_sectime) std::llround ((*seconds + passed) * (double) CLAP_SECTIME_FACTOR);
    }

    if (const auto meter = position->getTimeSignature())
    {
        add (CLAP_TRANSPORT_HAS_TIME_SIGNATURE);
        t.tsig_num = (std::uint16_t) meter->numerator;
        t.tsig_denom = (std::uint16_t) meter->denominator;
    }

    if (const auto loop = position->getLoopPoints(); loop && position->getIsLooping())
    {
        add (CLAP_TRANSPORT_IS_LOOP_ACTIVE);
        t.loop_start_beats = toBeats (loop->ppqStart);
        t.loop_end_beats = toBeats (loop->ppqEnd);
    }

    return t;
}

//==============================================================================
bool ClapInstance::isPlayed() const         { return juce::Time::getMillisecondCounter() - lastBlock < 200; }

/** Tells the plugin about changes while nothing is played, and hears of its own. */
void ClapInstance::flush()
{
    if (host->params == nullptr) return;
    const juce::ScopedLock hold (getCallbackLock());
    events.clear();
    addChangedParameters();
    std::optional<ClapHost::AudioThread> audioThread;
    if (isActivated) audioThread.emplace (*host);
    host->params->flush (host->plugin(), events.list(), &outgoing);
}

void ClapInstance::handleTold()
{
    const auto scope = toldPlaces.read (toldPlaces.getNumReady());
    scope.forEach ([this] (int i)
    {
        const auto now = told[(std::size_t) i];
        auto& p = *parameters[(std::size_t) now.index];
        if (now.type == CLAP_EVENT_PARAM_GESTURE_BEGIN)     p.beginChangeGesture();
        else if (now.type == CLAP_EVENT_PARAM_GESTURE_END)  p.endChangeGesture();
        else                                                p.sendValueChangedMessageToListeners (now.position);
    });
}

void ClapInstance::timerCallback()
{
    auto requests = host->takeRequests();
    const auto wants = [&] (int what) { return (requests & what) != 0; };

    if (wants (ClapHost::callback)) host->plugin()->on_main_thread (host->plugin());

    if (wants (ClapHost::restart) && isActivated)
    {
        const int before = getLatencySamples();
        prepareToPlay (rate, longestBlock);
        requests |= host->takeRequests();       // a plugin may only change its list of parameters in between
        if (before == getLatencySamples()) updateHostDisplay (ChangeDetails());
    }
    else if (wants (ClapHost::latencyChanged) && host->latency != nullptr)
    {
        setLatencySamples ((int) host->latency->get (host->plugin()));
    }

    // The engine then asks for the new ones, see refreshParameterList().
    // An export runs on a thread of its own, so there this waits.
    if (wants (ClapHost::rescanAll))
    {
        if (isNonRealtime())    { requests &= ~(int) ClapHost::rescanAll; host->request (ClapHost::rescanAll); }
        else                    hasOtherParameters = true;
    }

    if (! isPlayed() && (wants (ClapHost::flush) || std::any_of (changed.begin(), changed.end(), [] (auto& bits) { return bits.load() != 0; }))) flush();
    handleTold();

    if (wants (ClapHost::rescanValues))
    {
        readValues();
        for (auto* p : parameters) p->sendValueChangedMessageToListeners (p->getValue());
    }

    if (requests & (ClapHost::rescanAll | ClapHost::rescanTexts | ClapHost::stateChanged))
        updateHostDisplay (ChangeDetails().withParameterInfoChanged (wants (ClapHost::rescanAll | ClapHost::rescanTexts)).withNonParameterStateChanged (wants (ClapHost::stateChanged)));

    if (host->tail != nullptr && isActivated) tailSamples = (double) host->tail->get (host->plugin());
}

//==============================================================================
void ClapInstance::getStateInformation (juce::MemoryBlock& data)
{
    if (host->state == nullptr) return;
    if (! isPlayed()) flush();                  // so that the plugin knows the values it is asked for
    juce::MemoryOutputStream stream (data, false);

    const clap_ostream out { &stream, [] (const clap_ostream* s, const void* bytes, std::uint64_t size) -> std::int64_t
    {
        return static_cast<juce::MemoryOutputStream*> (s->ctx)->write (bytes, (std::size_t) size) ? (std::int64_t) size : -1;
    } };

    if (! host->state->save (host->plugin(), &out)) stream.reset();
}

void ClapInstance::setStateInformation (const void* data, int size)
{
    if (host->state == nullptr) return;
    juce::MemoryInputStream stream (data, (std::size_t) size, false);

    const clap_istream in { &stream, [] (const clap_istream* s, void* bytes, std::uint64_t wanted) -> std::int64_t
    {
        return static_cast<juce::MemoryInputStream*> (s->ctx)->read (bytes, (int) juce::jmin<std::uint64_t> (wanted, 1 << 30));
    } };

    for (auto& bits : changed) bits = 0;        // the state says what they are
    hasRefusedSettings = ! host->state->load (host->plugin(), &in);
    readValues();
}

std::optional<juce::String> ClapInstance::getNameForMidiNoteNumber (int note, int channel)
{
    if (host->noteNames == nullptr) return {};
    for (std::uint32_t i = 0; i < host->noteNames->count (host->plugin()); ++i)
        if (clap_note_name name {}; host->noteNames->get (host->plugin(), i, &name) && name.key == note && (name.channel < 0 || name.channel == channel - 1))
            return juce::String (juce::CharPointer_UTF8 (name.name));
    return {};
}

bool ClapInstance::hasEditor() const                            { return ClapEditor::isPossible (*host); }
juce::AudioProcessorEditor* ClapInstance::createEditor()        { return ClapEditor::create (*this); }
}
