#pragma once

#include "dsp/impulse/ImpulseShaper.h"
#include "ui/controls/Button.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::ui
{
/** What comes back for a click, with the left ear above the middle and the right ear below, in decibels
    over time. It is the response that is heard, after everything that shapes it. An audio file can be
    dropped on it to take the place of the built-in space. */
class ImpulseDisplay final : public DeviceDisplay, public juce::FileDragAndDropTarget
{
public:
    using DeviceDisplay::DeviceDisplay;

    void refresh() override;
    void paintOverChildren (juce::Graphics&) override;

    bool hasFile() const                                    { return caption.isNotEmpty() && ! isWrong; }
    void showMenu();

    bool isInterestedInFileDrag (const juce::StringArray&) override;
    void fileDragEnter (const juce::StringArray&, int, int) override    { isDropTarget = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override               { isDropTarget = false; repaint(); }
    void filesDropped (const juce::StringArray&, int, int) override;

private:
    static constexpr float quietest = -72.0f;

    std::shared_ptr<const dsp::ImpulseOutline> outline;
    juce::String caption;                                   // the user's file, or what is wrong with it
    bool isWrong = false, isDropTarget = false;
    double tempo = 120.0;
    std::unique_ptr<juce::FileChooser> chooser;

    double predelay() const;                                // seconds
    double span() const;                                    // seconds across the drawing
    float bottom() const                                    { return (float) getHeight() - 14.0f; }
    std::vector<Handle> handles() const override;
    void draw (juce::Graphics&) override;
    void drawTime (juce::Graphics&) const;
};

class ConvolutionView final : public DeviceView
{
public:
    explicit ConvolutionView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 800; }
    void refresh() override;
    void resized() override;

private:
    ImpulseDisplay display { device };
    Button file { "Impulse file: open or remove", Icon::folder };
};
}
