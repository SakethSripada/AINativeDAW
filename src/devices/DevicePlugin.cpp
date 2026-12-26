#include "DevicePlugin.h"
#include "model/Patterns.h"

namespace daw::devices
{
namespace
{
const juce::Identifier valuesId { "DAW_VALUES" };

juce::String toString (std::string_view text)       { return { text.data(), text.size() }; }

juce::NormalisableRange<float> rangeOf (const dsp::ParameterInfo& p)
{
    if (! p.choices.empty())
        return { 0.0f, (float) p.choices.size() - 1.0f, 1.0f };

    if (p.scale == dsp::Scale::logarithmic)
        return { p.min, p.max,
                 [] (float low, float high, float x) { return low * std::pow (high / low, x); },
                 [] (float low, float high, float v) { return std::log (v / low) / std::log (high / low); } };

    return { p.min, p.max };
}
}

//==============================================================================
DeviceParameter::DeviceParameter (te::AutomatableEditItem& owner, const dsp::ParameterInfo& p, juce::ValueTree values)
    : AutomatableParameter (toString (p.storedId()), toString (p.name), owner, rangeOf (p)), info (p)
{
    // Not undoable here: commands record parameter changes themselves. Only values that differ
    // from the default are saved, so a released device's defaults must never change.
    stored.referTo (values, juce::Identifier (toString (p.storedId())), nullptr, p.defaultValue);
    attachToCurrentValue (stored);
    setParameter (allowed (stored), juce::dontSendNotification);
}

DeviceParameter::~DeviceParameter()     { notifyListenersOfDeletion(); detachFromCurrentValue(); }

void DeviceParameter::loadFrom (const juce::ValueTree& values)
{
    setParameter (allowed (values.getProperty (stored.getPropertyID(), info.defaultValue)), juce::sendNotificationSync);
}

float DeviceParameter::allowed (float value) const
{
    return std::isfinite (value) ? snapToState (valueRange.getRange().clipValue (value)) : info.defaultValue;
}

juce::String DeviceParameter::getLabelForValue (float value) const
{
    const auto index = (std::size_t) juce::jmax (0, juce::roundToInt (value));
    return index < info.choices.size() ? toString (info.choices[index]) : juce::String();
}

juce::StringArray DeviceParameter::getAllLabels() const
{
    juce::StringArray labels;
    for (auto& choice : info.choices) labels.add (toString (choice));
    return labels;
}

void DeviceParameter::parameterChanged (float, bool byAutomation)
{
    if (! byAutomation && ! info.automatable && onFixedValueChanged)
        onFixedValueChanged();
}

//==============================================================================
const char* DevicePlugin::xmlTypeName = ids::devicePluginType;

juce::ValueTree DevicePlugin::createState (std::string_view deviceType)
{
    const auto* known = findType (deviceType);
    return { te::IDs::PLUGIN, { { te::IDs::type, xmlTypeName }, { ids::deviceType, toString (known != nullptr ? known->storedId() : deviceType) } } };
}

DevicePlugin::DevicePlugin (te::PluginCreationInfo info)
    : Plugin (info),
      deviceType (findType (state[ids::deviceType].toString().toStdString())),
      songPosition (te::createPosition (edit.tempoSequence))
{
    if (deviceType == nullptr)
        return;

    device = deviceType->create();
    const auto values = state.getOrCreateChildWithName (valuesId, nullptr);

    for (auto& p : device->parameters())
    {
        const te::AutomatableParameter::Ptr parameter (new DeviceParameter (*this, p, values));
        addAutomatableParameter (parameter);
        parameterList.push_back (static_cast<DeviceParameter*> (parameter.get()));
        parameterList.back()->onFixedValueChanged = [this] { fixedValueChanged(); };
    }

    appliedValues.resize (parameterList.size(), std::numeric_limits<float>::quiet_NaN());

    isSidechainRouted = state.hasProperty (te::IDs::sidechainSourceID);
    writtenNotes.resize (changesNotes() ? NoteInput::maxEvents : 0);
    readKeyboard();
    if (device->followsKey()) songKey = std::make_unique<SongKey> (edit);

    if (! device->data().empty())
    {
        dataLoader = std::make_unique<DataLoader> (device);
        for (std::size_t i = 0; i < device->data().size(); ++i)
            if (const auto text = dataText (i); ! text.empty()) dataLoader->load (i, text);
    }

    if (deviceType->prepareSample != nullptr)
    {
        loader = std::make_unique<SampleLoader> (*device, deviceType->prepareSample);
        if (state.hasProperty (ids::sample)) loadSample();
    }
}

DevicePlugin::~DevicePlugin()
{
    for (auto* p : parameterList) p->onFixedValueChanged = nullptr;
    notifyListenersOfDeletion();                        // deletes the parameters
}

void DevicePlugin::loadSample()
{
    const auto path = state[ids::sample].toString();
    if (path.isEmpty()) loader->clear();
    else                loader->load (juce::File (path));
}

const juce::Identifier& placeOf (const dsp::DataInfo& info)
{
    return info.kind == dsp::DataInfo::Kind::file ? ids::deviceFiles : ids::deviceTexts;
}

std::string DevicePlugin::dataText (std::size_t index) const
{
    const auto& info = device->data()[index];
    return state.getChildWithName (placeOf (info))[juce::Identifier (toString (info.id))].toString().toStdString();
}

Status DevicePlugin::setDataText (std::size_t index, const std::string& given, juce::UndoManager& undo)
{
    const auto text = dataLoader->check (index, given);
    if (! text) return text.error();

    const auto& info = device->data()[index];
    const juce::Identifier id (toString (info.id));
    auto texts = state.getOrCreateChildWithName (placeOf (info), &undo);
    if (text->empty()) texts.removeProperty (id, &undo);
    else               texts.setProperty (id, juce::String::fromUTF8 (text->c_str()), &undo);
    return Ok {};
}

std::string DevicePlugin::dataError (std::size_t index) const       { return dataLoader->error (index); }

void DevicePlugin::loadText (const juce::Identifier& id)
{
    for (std::size_t i = 0; i < device->data().size(); ++i)
        if (id == juce::StringRef (toString (device->data()[i].id))) dataLoader->load (i, dataText (i));
}

void DevicePlugin::readKeyboard()
{
    const NoteInput::Keyboard usual;
    sensesFingers = state.getProperty (ids::sensesFingers, usual.sensesFingers);
    bendRange = state.getProperty (ids::bendRange, usual.bendRange);
}

void DevicePlugin::waitUntilLoaded() const
{
    if (loader != nullptr)     loader->waitUntilLoaded();
    if (dataLoader != nullptr) dataLoader->waitUntilLoaded();
}

void DevicePlugin::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (tree == state && property == ids::sample && loader != nullptr)
        loadSample();

    if (dataLoader != nullptr && tree.getParent() == state && (tree.hasType (ids::deviceTexts) || tree.hasType (ids::deviceFiles)))
        loadText (property);

    if (tree == state && (property == ids::sensesFingers || property == ids::bendRange))
        readKeyboard();

    if (tree == state && property == te::IDs::sidechainSourceID)
        isSidechainRouted = state.hasProperty (te::IDs::sidechainSourceID);

    Plugin::valueTreePropertyChanged (tree, property);
}

void waitForSamples (te::Edit& edit)
{
    for (auto* plugin : edit.getPluginCache().getPlugins())
        if (const auto* device = dynamic_cast<DevicePlugin*> (plugin))
            device->waitUntilLoaded();
}

juce::String DevicePlugin::getName() const
{
    return deviceType != nullptr ? toString (deviceType->name) : "Unknown device (" + state[ids::deviceType].toString() + ")";
}

bool DevicePlugin::producesAudioWhenNoAudioInput()
{
    return isSynth() || ! noTail() || Plugin::producesAudioWhenNoAudioInput();
}

te::Plugin::BusLayout DevicePlugin::getBusses() const
{
    auto layout = BusLayout::singleStereoInOut();
    if (device != nullptr && device->hasSidechain()) layout.inputs.push_back (te::ChannelConfiguration::stereo());
    return layout;
}

void DevicePlugin::getChannelNames (juce::StringArray* ins, juce::StringArray* outs)
{
    Plugin::getChannelNames (ins, outs);
    if (ins != nullptr && device != nullptr && device->hasSidechain()) ins->addArray ({ "Sidechain left", "Sidechain right" });
}

//==============================================================================
void DevicePlugin::initialise (const te::PluginInitialisationInfo& info)
{
    sampleRate = info.sampleRate;
    maxBlockSize = juce::jmax (1, info.blockSizeSamples);
    prepareDevice();
    updateChokes();
    updateNextPlugin();
}

void DevicePlugin::initialiseWithoutStopping (const te::PluginInitialisationInfo&)
{
    updateChokes();
    updateNextPlugin();
}

/** Finds out who gets the notes, which any change to the chain can alter. */
void DevicePlugin::updateNextPlugin()
{
    if (! takesNotes()) return;

    te::Plugin* thirdParty = nullptr;
    auto to = NoteOutlet::To::plugin;

    if (auto* list = getOwnerList())
        for (int i = list->indexOf (this) + 1; i > 0 && i < list->size(); ++i)
        {
            if (const auto* next = dynamic_cast<DevicePlugin*> ((*list)[i]); next != nullptr && next->takesNotes()) { to = NoteOutlet::To::builtIn; break; }
            if (dynamic_cast<te::ExternalPlugin*> ((*list)[i]) != nullptr) { thirdParty = (*list)[i]; break; }
        }

    notesGoTo = to;

    // It would never hear the end of notes it got directly until now.
    if (changesNotes() && thirdParty != nullptr && thirdParty != nextPlugin.get()) thirdParty->midiPanic();
    nextPlugin = thirdParty;
}

void DevicePlugin::valueTreeParentChanged (juce::ValueTree& tree)
{
    // Nor of those that this one started. Built-in devices notice by themselves.
    if (tree == state && ! state.getParent().isValid() && changesNotes())
        if (auto* next = nextPlugin.get()) next->midiPanic();

    Plugin::valueTreeParentChanged (tree);
}

/** Called whenever playback is built, which any change to the notes brings about. */
void DevicePlugin::updateChokes()
{
    if (! isSynth()) return;
    auto beats = std::make_shared<std::vector<double>>();
    if (const auto* track = dynamic_cast<te::AudioTrack*> (getOwnerTrack()))
        for (auto tick : patterns::chokesOn (*track)) beats->push_back (notation::toBeats (tick));
    chokeBeats.publish (std::move (beats));
}

void DevicePlugin::prepareDevice()
{
    if (device == nullptr) return;

    const juce::SpinLock::ScopedLockType hold (deviceLock);
    applyParameters (true);
    device->prepare ({ sampleRate, maxBlockSize, edit.isRendering() });
    rest.prepare (sampleRate, NoteInput::maxEvents);
    silenceDevice();
    latencySamples = device->latencySamples();
    beforeDevice.setSize (2, device->isInstrument() || changesNotes() ? 0 : maxBlockSize, false, false, true);
    newFor = 0;
    const auto* playback = edit.getCurrentPlaybackContext();
    joinsWhatPlays = playback != nullptr && playback->isPlaying();
    leftFor = 0;
    leaving = Leaving::no;
}

namespace { constexpr double blendSeconds = 0.01; }

bool DevicePlugin::isStillNew (bool isSongPlaying) const
{
    if (isSongPlaying && ! joinsWhatPlays) return false;
    return beforeDevice.getNumSamples() > 0 && ! edit.isRendering() && newFor < latencySamples + 2 * juce::roundToInt (blendSeconds * sampleRate);
}

/** What begins at once would be heard again later as a click, from delays inside the device. */
void DevicePlugin::easeInput (juce::AudioBuffer<float>& buffer, int start, int num) const
{
    const auto length = (float) (blendSeconds * sampleRate);

    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < num && (float) (newFor + i) < length; ++i)
            buffer.getWritePointer (c, start)[i] *= (float) (newFor + i) / length;
}

void DevicePlugin::blendIn (juce::AudioBuffer<float>& buffer, int start, int num)
{
    const auto length = (float) (blendSeconds * sampleRate);

    for (int c = 0; c < 2; ++c)
    {
        auto* samples = buffer.getWritePointer (c, start);
        const auto* before = beforeDevice.getReadPointer (c);

        for (int i = 0; i < num; ++i)
        {
            const auto part = juce::jlimit (0.0f, 1.0f, ((float) (newFor + i - latencySamples) - length) / length);
            samples[i] = before[i] + part * (samples[i] - before[i]);
        }
    }

    newFor += num;
}

void DevicePlugin::blendOut (juce::AudioBuffer<float>& buffer, int start, int num)
{
    const auto length = (float) (blendSeconds * sampleRate);
    const bool hasInput = beforeDevice.getNumSamples() >= num;

    for (int c = 0; c < 2; ++c)
    {
        auto* samples = buffer.getWritePointer (c, start);
        const auto* before = hasInput ? beforeDevice.getReadPointer (c) : nullptr;

        for (int i = 0; i < num; ++i)
        {
            const auto part = juce::jlimit (0.0f, 1.0f, (float) (leftFor + i) / length), input = before != nullptr ? before[i] : 0.0f;
            samples[i] += part * (input - samples[i]);
        }
    }

    leftFor += num;
    if ((float) leftFor >= length) leaving = Leaving::done;
}

/** Whether the audio thread has been here just now. */
bool DevicePlugin::isPlaying() const
{
    constexpr juce::uint32 recently = 100;
    const auto last = lastHeard.load();
    return last != 0 && juce::Time::getMillisecondCounter() - last < recently;
}

void DevicePlugin::fixedValueChanged()
{
    if (baseClassNeedsInitialising()) return;           // it will be prepared before it plays
    if (changesNotes() || edit.isRendering() || ! isPlaying()) return prepareAgain();
    if (leaving == Leaving::no) leaving = Leaving::blending;
    startTimer (5);
}

void DevicePlugin::timerCallback()
{
    if (leaving == Leaving::blending && isPlaying()) return;
    prepareAgain();
}

void DevicePlugin::prepareAgain()
{
    stopTimer();
    const int before = latencySamples;
    prepareDevice();

    if (latencySamples != before)
        edit.restartPlayback();                         // other tracks are delayed to match
}

/** Audio thread, or while it can't process. */
void DevicePlugin::silenceDevice()
{
    device->reset();
    rest.reset();
    noteInput.reset();
    keys.releaseAll();
    mustEndNotes = true;
}

void DevicePlugin::reset()                              { resetRequested = true; }

void DevicePlugin::restorePluginStateFromValueTree (const juce::ValueTree& source)
{
    const auto values = source.getChildWithName (valuesId);
    for (auto* p : parameterList) p->loadFrom (values);

    for (auto type : { ids::deviceTexts, ids::deviceFiles })
        if (dataLoader != nullptr) state.getOrCreateChildWithName (type, nullptr).copyPropertiesFrom (source.getChildWithName (type), nullptr);
}

DeviceParameter* DevicePlugin::parameter (std::string_view id) const
{
    for (auto* p : parameterList)
        if (p->info.id == id) return p;

    return nullptr;
}

namespace
{
bool isReduction (const dsp::MeterInfo& m)      { return m.id == "gainReduction" || m.id.ends_with (".gainChange"); }
}

bool DevicePlugin::showsReduction() const
{
    if (device == nullptr) return false;
    const auto meters = device->meters();
    return std::any_of (meters.begin(), meters.end(), isReduction);
}

float DevicePlugin::reduction() const
{
    if (device == nullptr) return 0.0f;
    const auto meters = device->meters();
    float most = 0.0f;
    for (std::size_t i = 0; i < meters.size(); ++i)
        if (isReduction (meters[i])) most = std::max (most, meters[i].id == "gainReduction" ? std::abs (device->meterValue (i)) : -device->meterValue (i));
    return most;
}

DeviceParameter* DevicePlugin::bypassParameter() const      { return parameter (bypassId); }

//==============================================================================
void DevicePlugin::applyParameters (bool includingFixed)
{
    for (std::size_t i = 0; i < parameterList.size(); ++i)
    {
        const auto& p = *parameterList[i];
        const float value = p.getCurrentValue();

        if (value != appliedValues[i] && (p.info.automatable || includingFixed))
        {
            device->setParameter (i, value);
            appliedValues[i] = value;
            rest.wake();
        }
    }
}

/** The samples of this block at which another track cuts this one off. */
std::size_t DevicePlugin::findChokes (const te::PluginRenderContext& context, std::span<int> samples)
{
    chokeBeats.update();
    const auto* beats = chokeBeats.latest().get();
    if (beats == nullptr || beats->empty() || ! context.isPlaying) return 0;

    const auto beatAt = [&] (te::TimePosition time) { songPosition.set (time); return songPosition.getBeats().inBeats(); };
    const double end = beatAt (context.editTime.getEnd()), start = beatAt (context.editTime.getStart());
    if (end <= start) return 0;

    const double samplesPerBeat = context.bufferNumSamples / (end - start);
    std::size_t count = 0;

    for (auto next = std::lower_bound (beats->begin(), beats->end(), start); next != beats->end() && *next < end && count < samples.size(); ++next)
        samples[count++] = std::min (context.bufferNumSamples - 1, (int) ((*next - start) * samplesPerBeat));

    return count;
}

void DevicePlugin::applyToBuffer (const te::PluginRenderContext& context)
{
    if (device == nullptr || context.destBuffer == nullptr || context.destBuffer->getNumChannels() < 2)
        return;

    // Only taken while a setting that needs preparing changes, when a gap is expected.
    const juce::SpinLock::ScopedTryLockType hold (deviceLock);
    if (! hold.isLocked())
    {
        if (changesNotes() && context.bufferForMidiMessages != nullptr) context.bufferForMidiMessages->clear();
        return;
    }

    const juce::ScopedNoDenormals noDenormals;

    if (resetRequested.exchange (false)) silenceDevice();
    applyParameters (false);

    if (changesNotes() && isBypassed() != wasBypassed)
    {
        wasBypassed = ! wasBypassed;
        silenceDevice();
    }

    songPosition.set (context.editTime.getStart());
    dsp::Transport transport { .beatsPerMinute = songPosition.getTempo(), .beatPosition = songPosition.getPPQTime(), .isPlaying = context.isPlaying };
    if (songKey != nullptr) songKey->writeTo (transport);
    std::span<const dsp::NoteEvent> events;
    std::array<int, 64> chokes;
    const auto numChokes = findChokes (context, chokes);

    if (context.bufferForMidiMessages != nullptr && takesNotes())
    {
        auto& midi = *context.bufferForMidiMessages;
        const NoteInput::Timing timing { sampleRate, 60.0 / transport.beatsPerMinute, context.midiBufferOffset, context.bufferNumSamples,
                                         { chokes.data(), numChokes }, maxBlockSize };
        noteInput.setKeyboard ({ sensesFingers.load (std::memory_order_relaxed), bendRange.load (std::memory_order_relaxed) });
        events = noteInput.read (midi, timing);
        keys.take (events);

        if (changesNotes())
        {
            midi.isAllNotesOff = std::exchange (mustEndNotes, false) || midi.isAllNotesOff;
            noteOutlet.send (wasBypassed ? events : runNoteEffect (context, transport, events), midi, noteInput, timing, notesGoTo.load());
            return;
        }

        // What a note effect sent here is no use to a plugin that comes later.
        if (noteInput.isLinked() && notesGoTo.load() == NoteOutlet::To::plugin)
            noteOutlet.send (events, midi, noteInput, timing, NoteOutlet::To::plugin);
    }

    if (const int texts = dataLoader != nullptr ? dataLoader->numLoaded() : 0; std::exchange (heardTexts, texts) != texts) rest.wake();

    lastHeard = juce::Time::getMillisecondCounter();
    const bool isLeaving = leaving != Leaving::no, isNew = isStillNew (context.isPlaying) && context.bufferNumSamples <= beforeDevice.getNumSamples();
    if (isNew || (isLeaving && context.bufferNumSamples <= beforeDevice.getNumSamples()))
        for (int c = 0; c < 2; ++c) beforeDevice.copyFrom (c, 0, *context.destBuffer, c, context.bufferStartSample, context.bufferNumSamples);
    if (isNew) easeInput (*context.destBuffer, context.bufferStartSample, context.bufferNumSamples);
    processInChunks (context, transport, events, [this] (dsp::Block& block, int) { rest.process (*device, block); });
    if (isNew) blendIn (*context.destBuffer, context.bufferStartSample, context.bufferNumSamples);
    if (isLeaving) blendOut (*context.destBuffer, context.bufferStartSample, context.bufferNumSamples);

    for (int channel = 2; channel < context.destBuffer->getNumChannels(); ++channel)
        context.destBuffer->clear (channel, context.bufferStartSample, context.bufferNumSamples);
}

bool DevicePlugin::isBypassed() const
{
    const auto* bypass = bypassParameter();
    return bypass != nullptr && bypass->getCurrentValue() >= 0.5f;
}

/** The result is valid until the next call. */
std::span<const dsp::NoteEvent> DevicePlugin::runNoteEffect (const te::PluginRenderContext& context, dsp::Transport transport,
                                                             std::span<const dsp::NoteEvent> events)
{
    const std::span room (writtenNotes);
    std::size_t count = 0;

    processInChunks (context, transport, events, [&] (dsp::Block& block, int firstSample)
    {
        dsp::NoteOutput output (room.subspan (count));
        device->processNotes (block, output);
        int earliest = 0;

        for (auto& event : room.subspan (count, output.written().size()))
        {
            earliest = std::clamp (event.sampleOffset, earliest, std::max (earliest, block.numSamples - 1));
            event.sampleOffset = firstSample + earliest;
        }

        count += output.written().size();
    });

    // The end of a note may have been among what didn't fit.
    if (count == room.size()) resetRequested = true;
    return room.first (count);
}

template <typename Process>
void DevicePlugin::processInChunks (const te::PluginRenderContext& context, dsp::Transport transport, std::span<const dsp::NoteEvent> events,
                                    Process&& process)
{
    auto& buffer = *context.destBuffer;
    const bool hasSidechain = isSidechainRouted && device->hasSidechain() && buffer.getNumChannels() >= 4;
    const double beatsPerSample = transport.isPlaying ? transport.beatsPerMinute / (60.0 * sampleRate) : 0.0;
    std::size_t nextEvent = 0;

    for (int done = 0; done < context.bufferNumSamples;)
    {
        const int start = context.bufferStartSample + done;
        dsp::Block block;
        block.left = buffer.getWritePointer (0, start);
        block.right = buffer.getWritePointer (1, start);
        block.numSamples = std::min (maxBlockSize, context.bufferNumSamples - done);
        block.sidechainLeft = hasSidechain ? buffer.getReadPointer (2, start) : nullptr;
        block.sidechainRight = hasSidechain ? buffer.getReadPointer (3, start) : nullptr;
        block.transport = transport;
        block.transport.beatPosition += done * beatsPerSample;

        if (done == 0 && block.numSamples == context.bufferNumSamples)
        {
            block.events = events;
        }
        else
        {
            std::size_t count = 0;

            for (; nextEvent < events.size() && events[nextEvent].sampleOffset < done + block.numSamples; ++nextEvent)
            {
                chunkEvents[count] = events[nextEvent];
                chunkEvents[count].sampleOffset -= done;
                ++count;
            }

            block.events = { chunkEvents.data(), count };
        }

        process (block, done);
        done += block.numSamples;
    }
}
}
