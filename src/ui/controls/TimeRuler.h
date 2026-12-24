#pragma once

#include "ui/support/CanvasDrag.h"
#include "ui/support/Scene.h"
#include "ui/support/Selection.h"

namespace daw::ui
{
/** Bar numbers above a timeline, with the loop and the head of the playhead. Clicking moves
    playback; dragging sets the loop. */
class TimeRuler final : public juce::Component, public HintSource
{
public:
    TimeRuler (const Scene&, const TimeAxis&);

    std::function<void (Ticks)> onLocate;
    std::function<void (TimeRange)> onLoopChanged;
    std::function<void()> onWholeSong;              // to be looped
    std::function<void (Ticks)> onMenu;             // for the right mouse button
    std::function<void (const juce::MouseEvent&, const juce::MouseWheelDetails&)> onWheel;

    Ticks grid = 0;                                 // what dragging sticks to
    Ticks end = 0;                                  // shades everything after this; 0 for no end

    std::optional<notation::BarMap> ownBars;        // instead of the song's, for a pattern
    bool showsLoop = true;                          // false where dragging has nothing to set

    void setLoop (TimeRange, bool isOn);
    void setProposed (std::optional<TimeRange> r)   { proposed = r; repaint(); }     // what a proposal affects
    void setPlayhead (int x);                       // -1 to hide it

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    const Scene& scene;
    const TimeAxis& axis;

    const notation::BarMap& bars() const            { return ownBars ? *ownBars : scene.bars(); }

    TimeRange loop;
    std::optional<TimeRange> proposed;
    bool isLoopOn = false, isDragging = false;
    int playheadX = -100;
    Ticks pressedAt = 0;
};
}
