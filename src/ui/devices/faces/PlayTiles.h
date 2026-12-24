#pragma once

#include "ui/devices/ShownDevice.h"
#include "ui/support/Hint.h"

namespace daw::ui
{
/** The three usual ways to play a sample, each a combination of settings: to its end, while a key is held, or around
    in a loop. With any other combination none is lit. */
class PlayTiles final : public juce::Component, public HintSource
{
public:
    explicit PlayTiles (ShownDevice& d) : device (d)    { setTitle ("How the sample plays"); }

    enum Way { oneShot, keys, loop, numWays };
    /** The one that is lit, or -1. */
    int current() const                                 { return shown; }
    juce::Rectangle<int> areaOf (int way) const;

    void refresh();
    void paint (juce::Graphics&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override   { if (std::exchange (hovered, -1) != -1) repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    ShownDevice& device;
    int shown = -1, hovered = -1;

    int wayAt (juce::Point<int>) const;
};
}
