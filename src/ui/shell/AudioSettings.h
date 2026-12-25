#pragma once

#include "ui/controls/CheckBox.h"
#include "ui/controls/Choice.h"
#include "ui/controls/Form.h"
#include <tracktion_engine/tracktion_engine.h>

namespace daw::ui
{
/** The sound card and the MIDI keyboards. A choice takes effect at once, and rows that offer none are left out. */
class AudioSettings final : public juce::Component, private juce::ChangeListener
{
public:
    explicit AudioSettings (tracktion::engine::Engine&);
    ~AudioSettings() override;

    void resized() override         { form.setBounds (getLocalBounds()); }

private:
    using Setup = juce::AudioDeviceManager::AudioDeviceSetup;

    /** The output and the button that plays a tone there. */
    struct Output final : juce::Component
    {
        Dropdown choice { "Output" };
        Button test { "Play a test tone", Icon::none, "Test", Button::Face::solid };

        Output();
        void resized() override;
    };

    struct Keyboards final : juce::Component
    {
        static constexpr int rowHeight = 26;
        std::vector<std::unique_ptr<CheckBox>> boxes;
        void resized() override;
    };

    tracktion::engine::DeviceManager& engineDevices;
    juce::AudioDeviceManager& devices;
    Form form;
    Dropdown system { "System" }, channels { "Channels" }, input { "Input" }, rate { "Sample rate" }, buffer { "Buffer size" };
    Output output;
    Keyboards keyboards;
    Button panel { "The sound card's own settings", Icon::none, "Open", Button::Face::solid };
    int systemRow = 0, outputRow = 0, channelsRow = 0, inputRow = 0, rateRow = 0, bufferRow = 0, panelRow = 0, keyboardsRow = 0;
    juce::StringArray outputNames, inputNames;
    juce::String problem;

    template <class Change>
    void change (Change&&);
    void update();
    void updateKeyboards();
    void changeListenerCallback (juce::ChangeBroadcaster*) override     { update(); }
};
}
