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
    : AutomatableParameter (toString (p.id), toString (p.name), owner, rangeOf (p)), info (p)
{
    // Not undoable here: commands record parameter changes themselves. Only values that differ
    // from the default are saved, so a released device's defaults must never change.
    stored.referTo (values, juce::Identifier (toString (p.id)), nullptr, p.defaultValue);
    attachToCurrentValue (stored);
    updateFromAttachedValue();
}

DeviceParameter::~DeviceParameter()     { notifyListenersOfDeletion(); detachFromCurrentValue(); }

void DeviceParameter::loadFrom (const juce::ValueTree& values)
{
    setParameter (values.getProperty (stored.getPropertyID(), info.defaultValue), juce::sendNotificationSync);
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
    return { te::IDs::PLUGIN, { { te::IDs::type, xmlTypeName }, { ids::deviceType, toString (deviceType) } } };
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

void DevicePlugin::valueTreePropertyChanged (juce::ValueTree& tree, const juce::Identifier& property)
{
    if (tree == state && property == ids::sample && loader != nullptr)
        loadSample();

    if (tree == state && property == te::IDs::sidechainSourceID)
        isSidechainRouted = state.hasProperty (te::IDs::sidechainSourceID);

    Plugin::valueTreePropertyChanged (tree, property);
}

void waitForSamples (te::Edit& edit)
{
    for (auto* plugin : edit.getPluginCache().getPlugins())
        if (auto* device = dynamic_cast<DevicePlugin*> (plugin); device != nullptr && device->sampleLoader() != nullptr)
            device->sampleLoader()->waitUntilLoaded();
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
    device->prepare ({ sampleRate, maxBlockSize });
    device->reset();
    noteInput.reset();
    latencySamples = device->latencySamples();
}

void DevicePlugin::fixedValueChanged()
{
    if (baseClassNeedsInitialising()) return;           // it will be prepared before it plays

    const int before = latencySamples;
    prepareDevice();

    if (latencySamples != before)
        edit.restartPlayback();                         // other tracks are delayed to match
}

void DevicePlugin::reset()                              { resetRequested = true; }

void DevicePlugin::restorePluginStateFromValueTree (const juce::ValueTree& source)
{
    const auto values = source.getChildWithName (valuesId);
    for (auto* p : parameterList) p->loadFrom (values);
}

DeviceParameter* DevicePlugin::bypassParameter() const
{
    for (auto* p : parameterList)
        if (p->info.id == bypassId) return p;

    return nullptr;
}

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
    if (! hold.isLocked()) return;

    const juce::ScopedNoDenormals noDenormals;

    if (resetRequested.exchange (false))
    {
        device->reset();
        noteInput.reset();
    }

    applyParameters (false);

    songPosition.set (context.editTime.getStart());
    const dsp::Transport transport { songPosition.getTempo(), songPosition.getPPQTime(), context.isPlaying };
    std::span<const dsp::NoteEvent> events;
    std::array<int, 64> chokes;
    const auto numChokes = findChokes (context, chokes);

    if (context.bufferForMidiMessages != nullptr && device->takesNotes())
        events = noteInput.read (*context.bufferForMidiMessages,
                                 { sampleRate, 60.0 / transport.beatsPerMinute, context.midiBufferOffset, context.bufferNumSamples,
                                   { chokes.data(), numChokes } });

    processInChunks (context, transport, events);
}

void DevicePlugin::processInChunks (const te::PluginRenderContext& context, dsp::Transport transport, std::span<const dsp::NoteEvent> events)
{
    auto& buffer = *context.destBuffer;
    const bool hasSidechain = isSidechainRouted && device->hasSidechain() && buffer.getNumChannels() >= 4;
    const double beatsPerSample = transport.isPlaying ? transport.beatsPerMinute / (60.0 * sampleRate) : 0.0;
    std::array<dsp::NoteEvent, NoteInput::maxEvents> shifted;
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
                shifted[count] = events[nextEvent];
                shifted[count].sampleOffset -= done;
                ++count;
            }

            block.events = { shifted.data(), count };
        }

        device->process (block);
        done += block.numSamples;
    }

    for (int channel = 2; channel < buffer.getNumChannels(); ++channel)
        buffer.clear (channel, context.bufferStartSample, context.bufferNumSamples);
}
}
