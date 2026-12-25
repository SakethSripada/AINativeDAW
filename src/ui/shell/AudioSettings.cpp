#include "AudioSettings.h"

namespace daw::ui
{
namespace
{
namespace te = tracktion;
constexpr int wide = 320, narrow = 160;

/** Names as choices from 1 on. */
std::vector<Dropdown::Item> itemsOf (const juce::StringArray& names)
{
    std::vector<Dropdown::Item> items;
    for (auto& name : names) items.push_back ({ (int) items.size() + 1, name });
    return items;
}
}

AudioSettings::Output::Output()
{
    addAndMakeVisible (choice);
    addAndMakeVisible (test);
}

void AudioSettings::Output::resized()
{
    auto area = getLocalBounds();
    test.setBounds (area.removeFromRight (test.idealWidth()));
    choice.setBounds (area.withTrimmedRight (8));
}

void AudioSettings::Keyboards::resized()
{
    for (int y = 0; auto& box : boxes)
    {
        box->setBounds (0, y, juce::jmin (box->idealWidth(), getWidth()), rowHeight);
        y += rowHeight;
    }
}

//==============================================================================
AudioSettings::AudioSettings (te::Engine& engine) : engineDevices (engine.getDeviceManager()), devices (engineDevices.deviceManager)
{
    addAndMakeVisible (form);
    systemRow = form.addRow ("Audio system", system, narrow);
    outputRow = form.addRow ("Output", output, wide);
    channelsRow = form.addRow ("Output channels", channels, narrow);
    inputRow = form.addRow ("Input", input, wide - output.test.idealWidth() - 8);
    rateRow = form.addRow ("Sample rate", rate, narrow);
    bufferRow = form.addRow ("Buffer size", buffer, narrow);
    panelRow = form.addRow ("Card settings", panel, panel.idealWidth());
    keyboardsRow = form.addRow ("MIDI keyboards", keyboards, 0);

    system.onChange = [this] (int id)
    {
        devices.setCurrentAudioDeviceType (devices.getAvailableDeviceTypes()[id - 1]->getTypeName(), true);
        update();
    };
    output.choice.onChange = [this] (int id) { change ([&] (Setup& s)
    {
        s.outputDeviceName = outputNames[id - 1];
        s.useDefaultOutputChannels = true;
        if (auto* type = devices.getCurrentDeviceTypeObject(); type != nullptr && ! type->hasSeparateInputsAndOutputs() && s.inputDeviceName.isNotEmpty()) s.inputDeviceName = s.outputDeviceName;
    }); };
    channels.onChange = [this] (int id) { change ([&] (Setup& s)
    {
        s.useDefaultOutputChannels = false;
        s.outputChannels.clear();
        s.outputChannels.setRange (2 * (id - 1), 2, true);
    }); };
    input.onChange = [this] (int id) { change ([&] (Setup& s)
    {
        s.inputDeviceName = id == 1 ? juce::String() : inputNames[id - 2];
        s.useDefaultInputChannels = false;
        s.inputChannels.clear();
        if (id > 1) s.inputChannels.setRange (0, 32, true);
    }); };
    rate.onChange = [this] (int id)     { change ([&] (Setup& s) { s.sampleRate = id; }); };
    buffer.onChange = [this] (int id)   { change ([&] (Setup& s) { s.bufferSize = id; }); };
    output.test.onClick = [this]        { devices.playTestSound(); };
    panel.onClick = [this]
    {
        if (auto* device = devices.getCurrentAudioDevice(); device != nullptr && device->showControlPanel()) devices.restartLastAudioDevice();
    };

    for (auto* type : devices.getAvailableDeviceTypes()) type->scanForDevices();
    devices.addChangeListener (this);
    engineDevices.addChangeListener (this);
    update();
}

AudioSettings::~AudioSettings()
{
    engineDevices.removeChangeListener (this);
    devices.removeChangeListener (this);
}

template <class Change>
void AudioSettings::change (Change&& changeIt)
{
    auto setup = devices.getAudioDeviceSetup();
    changeIt (setup);
    problem = devices.setAudioDeviceSetup (setup, true);
    update();
}

void AudioSettings::update()
{
    const auto setup = devices.getAudioDeviceSetup();
    auto* type = devices.getCurrentDeviceTypeObject();
    auto* device = devices.getCurrentAudioDevice();
    const auto& types = devices.getAvailableDeviceTypes();

    juce::StringArray typeNames;
    for (auto* t : types) typeNames.add (t->getTypeName());
    system.setItems (itemsOf (typeNames));
    system.setSelected (types.indexOf (type) + 1);
    form.setShown (systemRow, types.size() > 1);

    outputNames = type != nullptr ? type->getDeviceNames (false) : juce::StringArray();
    output.choice.setItems (itemsOf (outputNames));
    output.choice.setSelected (outputNames.indexOf (setup.outputDeviceName) + 1);
    output.choice.setEnabled (! outputNames.isEmpty());
    output.choice.setTextWhenNone (outputNames.isEmpty() ? "None found" : "Choose");
    output.test.setEnabled (device != nullptr);
    form.setNote (outputRow, problem);

    std::vector<Dropdown::Item> pairs;
    if (device != nullptr)
        for (int c = 0; c + 1 < device->getOutputChannelNames().size(); c += 2)
            pairs.push_back ({ c / 2 + 1, juce::String (c + 1) + " and " + juce::String (c + 2) });
    form.setShown (channelsRow, pairs.size() > 1);
    channels.setItems (std::move (pairs));
    channels.setSelected (device != nullptr ? device->getActiveOutputChannels().findNextSetBit (0) / 2 + 1 : 0);

    // An input stays closed until something records, and then the system's own is opened unless one is chosen.
    inputNames = type != nullptr ? type->getDeviceNames (true) : juce::StringArray();
    auto inputs = itemsOf (inputNames);
    for (auto& i : inputs) ++i.id;
    inputs.insert (inputs.begin(), { 1, "System default" });
    input.setItems (std::move (inputs));
    input.setSelected (inputNames.indexOf (setup.inputDeviceName) + 2);
    form.setShown (inputRow, type != nullptr && type->hasSeparateInputsAndOutputs());

    std::vector<Dropdown::Item> rates, sizes;
    if (device != nullptr)
    {
        for (const double r : device->getAvailableSampleRates()) rates.push_back ({ juce::roundToInt (r), juce::String (r / 1000.0, std::fmod (r, 1000.0) == 0.0 ? 0 : 1) + " kHz" });
        const double hz = device->getCurrentSampleRate();
        for (const int size : device->getAvailableBufferSizes())
            sizes.push_back ({ size, juce::String (size) + (hz > 0 ? " (" + juce::String (1000.0 * size / hz, 1) + " ms)" : juce::String()) });
    }

    form.setShown (rateRow, ! rates.empty());
    form.setShown (bufferRow, ! sizes.empty());
    rate.setItems (std::move (rates));
    buffer.setItems (std::move (sizes));
    rate.setSelected (device != nullptr ? juce::roundToInt (device->getCurrentSampleRate()) : 0);
    buffer.setSelected (device != nullptr ? device->getCurrentBufferSizeSamples() : 0);
    form.setShown (panelRow, device != nullptr && device->hasControlPanel());
    updateKeyboards();
}

void AudioSettings::updateKeyboards()
{
    struct Known { juce::String id, name; bool isOn; };
    std::vector<Known> found;
    for (auto& d : engineDevices.getMidiInDevices())
        if (dynamic_cast<te::PhysicalMidiInputDevice*> (d.get()) != nullptr) found.push_back ({ d->getDeviceID(), d->getName(), d->isEnabled() });

    const bool isSame = std::ranges::equal (found, keyboards.boxes, [] (auto& k, auto& box) { return k.id == box->getComponentID() && k.name == box->getButtonText(); });
    if (! isSame)
    {
        keyboards.boxes.clear();
        for (auto& k : found)
        {
            auto& box = *keyboards.boxes.emplace_back (std::make_unique<CheckBox> (k.name));
            box.setComponentID (k.id);
            box.onClick = [this, id = k.id, &box] { if (const auto d = engineDevices.findMidiInputDeviceForID (id)) d->setEnabled (box.getToggleState()); };
            keyboards.addAndMakeVisible (box);
        }
        keyboards.resized();
    }

    for (std::size_t i = 0; i < found.size(); ++i) keyboards.boxes[i]->setToggleState (found[i].isOn, juce::dontSendNotification);
    form.setHeight (keyboardsRow, (int) found.size() * Keyboards::rowHeight);
    form.setShown (keyboardsRow, ! found.empty());
}
}
