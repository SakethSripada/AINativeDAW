#pragma once

#include "dsp/devices/kit/KitParameters.h"
#include "ui/devices/displays/DeviceDisplay.h"
#include "ui/devices/displays/SoundingNotes.h"

namespace daw::ui
{
/** The drums of a kit as pads that light up when they are played. A click hits one, louder near its top, and chooses
    whose settings are shown. Drums that cut each other off have the same mark. */
class KitPads final : public DeviceDisplay
{
public:
    explicit KitPads (ShownDevice& d) : DeviceDisplay (d)       { keepLayers (0.06f); }

    std::function<void (int pad)> onChoose;
    int chosen() const                              { return shown; }
    juce::Rectangle<int> areaOf (int pad) const;
    /** From 0 to 1, how brightly a pad is lit. */
    float light (int pad) const                     { return lights[(std::size_t) pad]; }

    void refresh() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override             { player.release(); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

    static juce::Colour colorOfChoke (int group);
    static juce::String nameOf (int pad)            { return juce::String (dsp::kit::pads[pad].name.data(), dsp::kit::pads[pad].name.size()); }

private:
    static constexpr int columns = 5, rows = 4, gap = 6, margin = 9;
    SoundingNotes notes { 0.6 };
    PlayingByMouse player { device };
    std::array<float, dsp::kit::numPads> lights {};
    int shown = 0, hovered = -1;

    int padAt (juce::Point<int>) const;             // -1 for none
    int choke (int pad) const;

    void press (const juce::MouseEvent&) override;
    void drawShape (juce::Graphics&) override;
    void draw (juce::Graphics&) override;
    void drawPad (juce::Graphics&, int pad) const;
    void drawState (juce::Graphics&, int pad) const;
    void drawLabels (juce::Graphics&, int pad) const;
};
}
