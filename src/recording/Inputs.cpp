#include "Inputs.h"

namespace daw::recording
{
namespace
{
/** Makes these the input's only targets. */
void setTargets (te::InputDeviceInstance& input, const std::map<int, bool>& wanted, const Project& project)
{
    std::map<te::EditItemID, bool> ids;
    for (auto [number, isRecorded] : wanted)
        if (auto* track = project.track (number)) ids[track->itemID] = isRecorded;

    for (auto target : input.getTargets())
        if (! ids.contains (target)) juce::ignoreUnused (input.removeTarget (target, nullptr));

    for (auto [id, isRecorded] : ids)
    {
        if (! input.getTargets().contains (id))
            if (const auto added = input.setTarget (id, false, nullptr); ! added) continue;

        if (input.isRecordingEnabled (id) != isRecorded) input.setRecordingEnabled (id, isRecorded);
    }
}

bool isSoundCard (const te::InputDevice& d)     { return d.getDeviceType() == te::InputDevice::waveDevice; }
}

Inputs::Inputs (const Project& p) : project (p)
{
    // The engine would otherwise add notes to whatever clip is there; Takes decides that.
    if (auto* device = keyboardDevice())
    {
        device->mergeRecordings = false;
        device->replaceExistingClips = false;
        device->setMonitorMode (te::InputDevice::MonitorMode::on);
    }
}

Inputs::~Inputs()
{
    stopLevels();
    armed.clear();
    keyboard = 0;
    connect();
}

te::MidiInputDevice* Inputs::keyboardDevice() const
{
    for (auto& device : project.edit().engine.getDeviceManager().getMidiInDevices())
        if (auto* all = dynamic_cast<te::VirtualMidiInputDevice*> (device.get()))
            if (all->useAllInputs) return all;

    return nullptr;
}

//==============================================================================
Status Inputs::openAudioInputs()
{
    auto& engineDevices = project.edit().engine.getDeviceManager();
    auto& devices = engineDevices.deviceManager;

    if (audioInputs().empty())
    {
        auto setup = devices.getAudioDeviceSetup();

        if (setup.inputDeviceName.isEmpty())
            if (auto* type = devices.getCurrentDeviceTypeObject())
            {
                const auto names = type->getDeviceNames (true);
                const bool isOneDevice = ! type->hasSeparateInputsAndOutputs();
                setup.inputDeviceName = isOneDevice ? setup.outputDeviceName : names[type->getDefaultDeviceIndex (true)];
            }

        if (setup.inputDeviceName.isEmpty()) return Error { "no microphone or audio input was found" };
        setup.useDefaultInputChannels = false;
        setup.inputChannels.setRange (0, 32, true);
        if (const auto problem = devices.setAudioDeviceSetup (setup, true); problem.isNotEmpty()) return Error { problem.toStdString() };
        devices.dispatchPendingMessages();              // the engine learns of the inputs now, and not after this call
        engineDevices.dispatchPendingUpdates();
    }

    if (audioInputs().empty()) return Error { "the sound card has no inputs that can be opened" };
    connect();
    return Ok {};
}

std::vector<AudioInput> Inputs::audioInputs() const
{
    std::vector<AudioInput> list;
    for (auto* device : project.edit().engine.getDeviceManager().getWaveInputDevices())
        if (isSoundCard (*device)) list.push_back ({ device->getDeviceID(), device->getName() });

    // The name of the microphone says more than "Input 1", and with several both are needed.
    if (const auto card = project.edit().engine.getDeviceManager().deviceManager.getAudioDeviceSetup().inputDeviceName; card.isNotEmpty())
        for (auto& input : list) input.name = list.size() == 1 ? card : input.name.substring (0, 1).toUpperCase() + input.name.substring (1) + ", " + card;
    return list;
}

std::map<juce::String, float> Inputs::audioLevels()
{
    std::map<juce::String, float> levels;

    for (auto* device : project.edit().engine.getDeviceManager().getWaveInputDevices())
    {
        if (! isSoundCard (*device)) continue;
        auto& client = meters[device->getDeviceID()];
        if (client == nullptr) client = std::make_unique<te::LevelMeasurer::Client>();

        float highest = 0;
        for (int c = 0; c < client->getNumChannelsUsed(); ++c) highest = std::max (highest, juce::Decibels::decibelsToGain (client->getAndClearAudioLevel (c).dB));
        levels[device->getDeviceID()] = highest;

        // The engine makes its devices anew when the sound card changes, and those don't know who listened before.
        device->levelMeasurer.removeClient (*client);
        device->levelMeasurer.addClient (*client);
    }

    std::erase_if (meters, [&] (auto& m) { return ! levels.contains (m.first); });
    return levels;
}

void Inputs::stopLevels()
{
    for (auto* device : project.edit().engine.getDeviceManager().getWaveInputDevices())
        if (const auto known = meters.find (device->getDeviceID()); known != meters.end()) device->levelMeasurer.removeClient (*known->second);
    meters.clear();
}

//==============================================================================
void Inputs::setKeyboardTrack (int track)
{
    if (std::exchange (keyboard, track) != track) connect();
}

void Inputs::noteOn (int pitch, int velocity)
{
    if (auto* device = keyboardDevice()) device->keyboardState.noteOn (1, pitch, (float) velocity / 127.0f);
}

void Inputs::noteOff (int pitch)
{
    if (auto* device = keyboardDevice()) device->keyboardState.noteOff (1, pitch, 0.5f);
}

Status Inputs::arm (int track, const juce::String& audioInput)
{
    if (dynamic_cast<te::AudioTrack*> (project.track (track)) == nullptr) return Error { "only tracks can be recorded, not groups" };

    if (audioInput.isNotEmpty())
    {
        if (const auto opened = openAudioInputs(); ! opened) return opened;
        const auto inputs = audioInputs();
        if (std::none_of (inputs.begin(), inputs.end(), [&] (auto& i) { return i.id == audioInput; })) return Error { "that audio input is not there any more" };
    }

    armed[track] = audioInput;
    connect();
    return Ok {};
}

void Inputs::disarm (int track)
{
    if (armed.erase (track) > 0) connect();
}

void Inputs::setMonitoring (bool on)
{
    if (std::exchange (monitors, on) != on) connect();
}

void Inputs::connect()
{
    auto& transport = project.edit().getTransport();
    transport.ensureContextAllocated();
    auto* context = transport.getCurrentPlaybackContext();
    if (context == nullptr) return;

    const auto* keys = keyboardDevice();

    for (auto* input : context->getAllInputs())
    {
        auto& device = input->getInputDevice();
        std::map<int, bool> targets;

        if (&device == keys)
        {
            if (keyboard != 0) targets[keyboard] = false;
            for (auto& [track, audio] : armed) if (audio.isEmpty()) targets[track] = true;
        }
        else if (isSoundCard (device))
        {
            for (auto& [track, audio] : armed) if (audio == device.getDeviceID()) targets[track] = true;
            device.setMonitorMode (monitors ? te::InputDevice::MonitorMode::automatic : te::InputDevice::MonitorMode::off);
        }
        else if (device.isTrackDevice()) continue;

        setTargets (*input, targets, project);
        input->dispatchPendingUpdates();
    }

    project.edit().dispatchPendingUpdatesSynchronously();
}
}
