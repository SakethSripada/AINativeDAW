#pragma once

#include "ui/devices/DeviceView.h"
#include "ui/devices/displays/DeviceDisplay.h"

namespace daw::dsp::timegate { struct Pattern; }

namespace daw::ui
{
/** The current pattern: how loud the sound is, and which moment of the song is heard. */
class GatePattern final : public DeviceDisplay
{
public:
    using DeviceDisplay::DeviceDisplay;

    void refresh() override;

private:
    float playhead = -1.0f;                 // 0 to 1, or -1 while stopped

    void draw (juce::Graphics&) override;
};

/** All patterns as small pictures. A click plays one. */
class GatePatternList final : public juce::Component, public HintSource
{
public:
    static constexpr int columns = 8, rows = 4;

    explicit GatePatternList (ShownDevice& d) : device (d)      { setOpaque (true); }

    void refresh();
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent& e) override     { setHovered (slotAt (e.getPosition())); }
    void mouseExit (const juce::MouseEvent&) override       { setHovered (-1); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    ShownDevice& device;
    int shown = -1, hovered = -1;

    juce::Rectangle<int> cell (int slot) const;
    int slotAt (juce::Point<int>) const;
    void setHovered (int slot);
};

class TimeGateView final : public DeviceView
{
public:
    explicit TimeGateView (std::unique_ptr<ShownDevice>);

    int idealWidth() const override         { return 770; }
    void refresh() override;
    void resized() override;

private:
    GatePattern pattern { device };
    GatePatternList list { device };
};
}
