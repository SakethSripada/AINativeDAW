#pragma once

#include "ui/controls/Button.h"
#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/WaveHistory.h"

namespace daw::ui
{
/** What the tone controls and the speaker do to each frequency: the amplifier alone as a thin line, and
    filled what the microphone hears. A cabinet file can be dropped on it. */
class AmpTone final : public DeviceDisplay, public juce::FileDragAndDropTarget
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
    static constexpr float highest = 30.0f, lowest = -36.0f;

    juce::String caption;                                   // the user's file, or what is wrong with it
    bool isWrong = false, isDropTarget = false;
    std::unique_ptr<juce::FileChooser> chooser;

    void draw (juce::Graphics&) override;
};

class AmpView final : public DeviceView
{
public:
    explicit AmpView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 860; }
    void refresh() override;
    void resized() override;

private:
    AmpTone tone { device };
    WaveHistory waves { device, { "Level", 24.0f, true } };
    Button file { "Cabinet file: open or remove", Icon::folder };
};
}
