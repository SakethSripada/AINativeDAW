#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include "ui/theme/Theme.h"

namespace daw::app
{
/** The window for choosing the sound card. */
class AudioSettings final : public juce::DocumentWindow
{
public:
    AudioSettings (juce::AudioDeviceManager& devices, juce::Component* owner)
        : DocumentWindow ("Audio settings", ui::colour::panel, DocumentWindow::closeButton)
    {
        auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (devices, 0, 2, 2, 2, true, false, true, false);
        selector->setSize (520, 420);
        setContentOwned (selector.release(), true);
        setUsingNativeTitleBar (true);
        centreAroundComponent (owner, getWidth(), getHeight());
        setVisible (true);
    }

    std::function<void()> onClose;
    void closeButtonPressed() override      { if (onClose) onClose(); }
};
}
