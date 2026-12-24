#include "ClapInstance.h"
#include "ClapEditor.h"
#include <bit>
#include <map>
#include <optional>

namespace daw::plugins::clap
{
namespace
{
constexpr int ticksPerSecond = 40, missedBytes = 8192;

juce::String fromUtf8 (const char* text)        { return juce::String (juce::CharPointer_UTF8 (text)); }

std::vector<clap_audio_port_info> portsOf (const ClapHost& host, bool isInput)
{
    std::vector<clap_audio_port_info> ports;
    if (host.audioPorts == nullptr) return ports;

    for (std::uint32_t i = 0; i < host.audioPorts->count (host.plugin(), isInput); ++i)
        if (clap_audio_port_info info {}; host.audioPorts->get (host.plugin(), i, isInput, &info)) ports.push_back (info);

    return ports;
}
}

juce::AudioProcessor::BusesProperties ClapInstance::busesOf (const ClapHost& host)
{
    BusesProperties buses;
    for (const bool isInput : { true, false })
        for (auto& port : portsOf (host, isInput))
            buses.addBus (isInput, fromUtf8 (port.name), juce::AudioChannelSet::canonicalChannelSet ((int) port.channel_count), true);
    return buses;
}

ClapInstance::ClapInstance (std::unique_ptr<ClapHost> h, juce::PluginDescription d)
    : AudioPluginInstance (busesOf (*h)), host (std::move (h)), description (std::move (d))
{
    outgoing = { this, pushEvent };

    if (host->notePorts != nullptr)
    {
        if (clap_note_port_info info {}; host->notePorts->count (host->plugin(), true) > 0 && host->notePorts->get (host->plugin(), 0, true, &info))
        {
            takesNotes = true;
            noteDialects = info.supported_dialects;
            preferredDialect = info.preferred_dialect;
        }

        givesNotes = host->notePorts->count (host->plugin(), false) > 0;
    }

    readParameters();
    notesOut.ensureSize (8192);
    missed.ensureSize (missedBytes);
    bendRanges.fill (2.0f);
    startTimerHz (ticksPerSecond);
}

ClapInstance::~ClapInstance()
{
    stopTimer();
    releaseResources();
}

//==============================================================================
void ClapInstance::readParameters()
{
    std::vector<clap_param_info> infos;
    std::map<juce::String, int> uses;

    if (host->params != nullptr)
        for (std::uint32_t i = 0; i < host->params->count (host->plugin()); ++i)
            if (clap_param_info info {}; host->params->get_info (host->plugin(), i, &info))
            {
                infos.push_back (info);
                ++uses[fromUtf8 (info.name)];
            }

    juce::AudioProcessorParameterGroup tree;
    parameters.clear();
    parameterPlaces.clear();
    bypass = nullptr;

    for (auto& info : infos)
    {
        // "Filter 1/Cutoff" and "Filter 2/Cutoff" need their module, a name of its own doesn't.
        auto name = fromUtf8 (info.name);
        if (uses[name] > 1)
            if (const auto module = fromUtf8 (info.module).trimCharactersAtEnd ("/").fromLastOccurrenceOf ("/", false, false); module.isNotEmpty()) name = module + " " + name;

        auto parameter = std::make_unique<ClapParameter> (*host, *this, info, name);
        if (info.flags & CLAP_PARAM_IS_BYPASS) bypass = parameter.get();
        parameterPlaces[info.id] = (int) parameters.size();
        parameters.push_back (parameter.get());
        tree.addChild (std::move (parameter));
    }

    changed = std::vector<std::atomic<std::uint32_t>> ((parameters.size() + 31) / 32);
    events.allocate (parameters.size() + 4096);
    setHostedParameterTree (std::move (tree));
    readValues();
}

void ClapInstance::refreshParameterList()
{
    if (! hasOtherParameters.exchange (false)) return;
    const juce::ScopedLock hold (getCallbackLock());
    toldPlaces.reset();

    // What was set and hasn't reached the plugin yet.
    std::map<clap_id, float> waiting;
    for (std::size_t i = 0; i < parameters.size(); ++i)
        if ((changed[i / 32].load() & (1u << (i % 32))) != 0) waiting[parameters[i]->info.id] = parameters[i]->getValue();

    readParameters();
    for (auto& [id, position] : waiting)
        if (const auto place = parameterPlaces.find (id); place != parameterPlaces.end()) parameters[(std::size_t) place->second]->setValue (position);
}

void ClapInstance::readValues()
{
    for (auto* p : parameters)
        if (double value = 0; host->params->get_value (host->plugin(), p->info.id, &value)) p->takeFromPlugin (value);
}

void ClapInstance::parameterWasSet (int index)
{
    changed[(std::size_t) index / 32].fetch_or (1u << (index % 32));
}

void ClapInstance::addChangedParameters()
{
    // The plugin's shortcuts to its parameters end with the list they came with.
    const bool isListOld = hasOtherParameters || host->isAsking (ClapHost::rescanAll);

    for (std::size_t word = 0; word < changed.size(); ++word)
        for (auto bits = changed[word].exchange (0); bits != 0; bits &= bits - 1)
        {
            const auto& p = *parameters[word * 32 + (std::size_t) std::countr_zero (bits)];
            events.add (clap_event_param_value { {}, p.info.id, isListOld ? nullptr : p.info.cookie, -1, -1, -1, -1, p.plainValue() }, CLAP_EVENT_PARAM_VALUE, 0);
        }
}

bool CLAP_ABI ClapInstance::pushEvent (const clap_output_events* list, const clap_event_header* event)
{
    auto& self = *static_cast<ClapInstance*> (list->ctx);
    if (event->space_id != CLAP_CORE_EVENT_SPACE_ID) return true;

    const auto tell = [&] (clap_id id, float position)
    {
        const auto place = self.parameterPlaces.find (id);
        if (place == self.parameterPlaces.end()) return;
        const auto scope = self.toldPlaces.write (1);
        scope.forEach ([&] (int i) { self.told[(std::size_t) i] = { place->second, event->type, position }; });
        if (scope.blockSize1 + scope.blockSize2 == 0) self.host->request (ClapHost::rescanValues);
    };

    const auto give = [&] (const juce::MidiMessage& m) { self.notesOut.addEvent (m, self.blockStart + (int) event->time); };

    switch (event->type)
    {
        case CLAP_EVENT_PARAM_VALUE:
        {
            const auto& e = *reinterpret_cast<const clap_event_param_value*> (event);
            const auto place = self.parameterPlaces.find (e.param_id);
            if (place == self.parameterPlaces.end()) break;

            // Some plugins fill in a note although the value isn't one of a note's own.
            auto& p = *self.parameters[(std::size_t) place->second];
            constexpr clap_param_info_flags forNotes = CLAP_PARAM_IS_AUTOMATABLE_PER_NOTE_ID | CLAP_PARAM_IS_AUTOMATABLE_PER_KEY;
            if ((p.info.flags & forNotes) != 0 && (e.note_id >= 0 || e.key >= 0)) break;
            p.takeFromPlugin (e.value);
            tell (e.param_id, p.getValue());
            break;
        }

        case CLAP_EVENT_PARAM_GESTURE_BEGIN:
        case CLAP_EVENT_PARAM_GESTURE_END:
            tell (reinterpret_cast<const clap_event_param_gesture*> (event)->param_id, 0);
            break;

        case CLAP_EVENT_NOTE_ON:
        case CLAP_EVENT_NOTE_OFF:
        {
            const auto& e = *reinterpret_cast<const clap_event_note*> (event);
            const int channel = juce::jlimit (1, 16, e.channel + 1);
            if (e.key >= 0) give (event->type == CLAP_EVENT_NOTE_ON ? juce::MidiMessage::noteOn (channel, e.key, (float) e.velocity) : juce::MidiMessage::noteOff (channel, e.key, (float) e.velocity));
            break;
        }

        case CLAP_EVENT_MIDI:
        {
            const auto& data = reinterpret_cast<const clap_event_midi*> (event)->data;
            give (juce::MidiMessage (data, juce::MidiMessage::getMessageLengthFromFirstByte (data[0])));
            break;
        }

        default: break;
    }

    return true;
}

//==============================================================================
void ClapInstance::prepareToPlay (double sampleRate, int blockSize)
{
    const juce::ScopedLock hold (getCallbackLock());
    deactivate();
    rate = sampleRate;
    longestBlock = juce::jmax (1, blockSize);
    preparePorts();

    if (host->render != nullptr) host->render->set (host->plugin(), isNonRealtime() ? CLAP_RENDER_OFFLINE : CLAP_RENDER_REALTIME);
    isActivated = host->plugin()->activate (host->plugin(), sampleRate, 1, (std::uint32_t) longestBlock);
    if (host->latency != nullptr) setLatencySamples ((int) host->latency->get (host->plugin()));
    tailSamples = host->tail != nullptr ? (double) host->tail->get (host->plugin()) : 0.0;
}

void ClapInstance::deactivate()
{
    if (isProcessing)
    {
        const ClapHost::AudioThread audioThread (*host);
        host->plugin()->stop_processing (host->plugin());
        isProcessing = false;
    }

    if (std::exchange (isActivated, false)) host->plugin()->deactivate (host->plugin());
}

void ClapInstance::releaseResources()
{
    const juce::ScopedLock hold (getCallbackLock());
    deactivate();
}

void ClapInstance::reset()
{
    const juce::ScopedLock hold (getCallbackLock());
    if (! isActivated) return;
    const ClapHost::AudioThread audioThread (*host);
    host->plugin()->reset (host->plugin());
}

void ClapInstance::setNonRealtime (bool isOffline) noexcept
{
    const bool isNew = isOffline != isNonRealtime();
    AudioProcessor::setNonRealtime (isOffline);
    if (isNew && host->render != nullptr && juce::MessageManager::existsAndIsCurrentThread()) host->render->set (host->plugin(), isOffline ? CLAP_RENDER_OFFLINE : CLAP_RENDER_REALTIME);
}

/** Every port of the plugin gets its channels, also those that nobody uses here. */
void ClapInstance::preparePorts()
{
    int numInputs = 0, widest = 1;

    const auto make = [&] (bool isInput, std::vector<Port>& ports, std::vector<clap_audio_buffer>& buffers)
    {
        ports.clear();
        for (auto& info : portsOf (*host, isInput))
        {
            ports.push_back ({ std::vector<float*> (info.channel_count), {} });
            if (isInput) numInputs += (int) info.channel_count;
            widest = juce::jmax (widest, (int) info.channel_count);
        }

        buffers.assign (ports.size(), {});
        for (std::size_t i = 0; i < ports.size(); ++i) buffers[i] = { ports[i].channels.data(), nullptr, (std::uint32_t) ports[i].channels.size(), 0, 0 };
    };

    make (true, inputPorts, inputBuffers);
    make (false, outputPorts, outputBuffers);
    inputCopy.setSize (juce::jmax (1, numInputs), longestBlock);
    unused.setSize (widest, longestBlock);
}

bool ClapInstance::isBusesLayoutSupported (const BusesLayout& layout) const
{
    for (const bool isInput : { true, false })
    {
        const auto& buses = isInput ? layout.inputBuses : layout.outputBuses;
        if (buses.size() != getBusCount (isInput)) return false;
        for (int i = 0; i < buses.size(); ++i)
            if (! buses[i].isDisabled() && buses[i].size() != getBus (isInput, i)->getDefaultLayout().size()) return false;
    }

    return true;
}

double ClapInstance::getTailLengthSeconds() const
{
    const double samples = tailSamples;
    return samples >= (double) std::numeric_limits<std::int32_t>::max() ? std::numeric_limits<double>::infinity() : rate > 0 ? samples / rate : 0.0;
}

//==============================================================================
void ClapInstance::processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    lastBlock = juce::Time::getMillisecondCounter();

    // An export has the time to wait, and may leave nothing out.
    std::optional<juce::ScopedLock> wait;
    if (isNonRealtime()) wait.emplace (getCallbackLock());
    const juce::ScopedTryLock hold (getCallbackLock());

    if (! hold.isLocked())
    {
        // A note that ends meanwhile would hang. All at 0, or the buffer would sort one block's notes among another's.
        if (takesNotes)
            for (const auto entry : midi)
                if (missed.data.size() + entry.numBytes + 16 < missedBytes) missed.addEvent (entry.data, entry.numBytes, 0);
        audio.clear();
        midi.clear();
        return;
    }

    if (! isActivated) { audio.clear(); midi.clear(); return; }

    const ClapHost::AudioThread audioThread (*host);
    if (! isProcessing)
    {
        isProcessing = host->plugin()->start_processing (host->plugin());
        if (! isProcessing) { audio.clear(); midi.clear(); return; }
    }

    const int length = audio.getNumSamples();
    notesOut.clear();

    // A block can be longer than what was announced, which plugins don't survive.
    for (blockStart = 0; blockStart < length; blockStart += longestBlock)
        processPart (audio, midi, juce::jmin (longestBlock, length - blockStart));

    midi.clear();
    midi.addEvents (notesOut, 0, length, 0);
}

void ClapInstance::processBlockBypassed (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
{
    // A plugin that has its own switch keeps its latency and fades. The engine sets the switch.
    if (bypass != nullptr) processBlock (audio, midi);
    else AudioProcessor::processBlockBypassed (audio, midi);
}
}
