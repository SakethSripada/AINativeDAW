#pragma once

#include "ui/controls/Button.h"

namespace daw::ui
{
/** Appears under the transport while there is no sound, with the reason and a way out. */
class DeviceBar final : public juce::Component
{
public:
    DeviceBar()
    {
        setOpaque (true);
        addAndMakeVisible (choose);
        choose.onClick = [this] { if (onChoose) onChoose(); };
    }

    std::function<void()> onChoose;

    /** Returns whether the bar came or went, so that the window lays itself out again. */
    bool setProblem (const juce::String& text)
    {
        if (std::exchange (problem, text) == text) return false;
        repaint();
        const bool shouldShow = text.isNotEmpty(), wasShown = isVisible();
        setVisible (shouldShow);
        return shouldShow != wasShown;
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colour::mute);
        g.setColour (colour::ink);
        drawText (g, "No sound: " + problem, TextStyle::strong, getLocalBounds().withTrimmedLeft (size::inset).withTrimmedRight (choose.getWidth() + 20));
    }

    void resized() override
    {
        choose.setBounds (getLocalBounds().removeFromRight (choose.idealWidth() + size::inset).withTrimmedRight (size::inset).withSizeKeepingCentre (choose.idealWidth(), 20));
    }

private:
    juce::String problem;
    Button choose { "Choose device", Icon::none, "Choose device", Button::Face::solid };
};
}
