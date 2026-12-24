#pragma once

#include "ui/support/Scene.h"
#include "ui/support/Selection.h"
#include "ui/support/timeline/Timeline.h"

namespace daw::ui
{
/** Bar numbers above a timeline, with the loop and the head of the playhead. Dragging in the upper
    half sets the loop, and in the lower half takes the playhead along. A click in either moves
    the playhead. */
class TimeRuler final : public juce::Component, public HintSource
{
public:
    TimeRuler (const Scene&, Timeline&, const TimeAxis&);

    std::function<void (Ticks)> onLocate;
    std::function<void (TimeRange)> onLoopChanged;
    std::function<std::function<void()>()> rememberLoop;        // gives what sets the loop back when a drag is canceled
    std::function<void()> onWholeSong;              // to be looped
    std::function<void (Ticks)> onMenu;             // for the right mouse button

    std::function<Ticks()> grid;                    // what dragging sticks to
    Ticks end = 0;                                  // shades everything after this; 0 for no end
    Ticks repeatsFrom = 0;                          // where a pattern begins to be repeated up to the end; 0 if it isn't

    std::optional<notation::BarMap> ownBars;        // instead of the song's, for a pattern
    bool showsLoop = true;                          // false where there is none, and all of it moves the playhead

    void setLoop (TimeRange, bool isOn);
    void setProposed (std::optional<TimeRange> r)   { proposed = r; repaint(); }     // what a proposal affects
    void setPlayhead (int x);                       // -1 to hide it

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override     { timeline.wheel (e, w); }
    void mouseMagnify (const juce::MouseEvent& e, float factor) override                           { timeline.magnify (e, factor); }
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

private:
    class LoopDrag;
    class PlayheadDrag;

    const Scene& scene;
    Timeline& timeline;
    const TimeAxis& axis;

    const notation::BarMap& bars() const            { return ownBars ? *ownBars : scene.bars(); }

    TimeRange loop;
    std::optional<TimeRange> proposed;
    bool isLoopOn = false;
    int playheadX = -100;

    bool isInLoopHalf (juce::Point<int> p) const    { return showsLoop && p.y < getHeight() / 2; }
    void locate (Ticks, juce::ModifierKeys) const;
};
}
