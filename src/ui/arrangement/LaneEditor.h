#pragma once

#include "ui/arrangement/LaneValues.h"
#include "ui/support/CanvasDrag.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
class ArrangementCanvas;

/** The automation lanes of the timeline: what they look like and what the pointer does in them.
    The canvas gives it the events that happen in a lane. */
class LaneEditor
{
public:
    using Lane = ArrangementLayout::Lane;

    struct Hit
    {
        enum class Part { none, empty, line, point };

        AutomationKey key;
        Part part = Part::none;
        int index = -1;             // the point, or the one that the line starts from: -1 before the first

        bool operator== (const Hit&) const = default;
        explicit operator bool() const      { return part != Part::none; }
    };

    LaneEditor (ArrangementCanvas&, const LaneValues&);

    void paint (juce::Graphics&, juce::Rectangle<int> visible) const;

    Hit hitTest (juce::Point<int> inCanvas) const;
    std::unique_ptr<CanvasDrag> beginDrag (const juce::MouseEvent&);
    void doubleClick (const juce::MouseEvent&);
    Hint hintAt (juce::Point<int>, juce::ModifierKeys) const;
    juce::MouseCursor cursorAt (juce::Point<int>) const;

    /** True if something has to be drawn again. */
    bool setHovered (const Hit& h)          { return ! (std::exchange (hovered, h) == h); }

    /** Puts down what was copied from this lane or another. */
    void paste (const AutomationKey&, Ticks at);

    /** The selected points of a lane, as far as they are still in its curve. Only one lane has any. */
    std::vector<AutomationPoint> selectedOn (const AutomationKey&) const;
    void select (const AutomationKey&, std::vector<AutomationPoint>);
    bool hasSelection() const                           { return ! selectedOn (selectedKey).empty(); }
    bool clearSelection();                              // whether there was one
    void deleteSelected();
    void copySelected();
    void moveSelected (Ticks distance, float up);

    /** Between a level from 0 to 1 and a height in the canvas. */
    float yOf (const Lane&, float level) const;
    float levelAt (const Lane&, float y) const;

    const Lane* laneOf (const AutomationKey&) const;
    juce::String textFor (const AutomationKey&, float level) const;

    ArrangementCanvas& canvas;
    Workspace& workspace;

private:
    const LaneValues& values;
    Hit hovered;
    AutomationKey selectedKey;
    std::vector<AutomationPoint> selected;

    const std::vector<AutomationPoint>& pointsOf (const AutomationKey&) const;
    float xOf (Ticks) const;
    void paintLane (juce::Graphics&, const Lane&, juce::Rectangle<int> visible) const;
    void paintValue (juce::Graphics&, const Lane&, const AutomationPoint&) const;
    void askForValue (const AutomationKey&, int index);
    void showLineMenu (const AutomationKey&, int index, Ticks at);
    TimeRange stretchAt (const AutomationKey&, Ticks) const;
};

/** Whether two are the same point. A level that went through the project comes back a little rounded. */
bool isSame (const AutomationPoint&, const AutomationPoint&);

/** A curve with some of its points elsewhere, and where those are then. They take away the others that they
    pass over, but not those that lay between them. */
struct MovedPoints { std::vector<AutomationPoint> curve, moved; };
MovedPoints movePoints (const std::vector<AutomationPoint>& curve, const std::vector<AutomationPoint>& which, Ticks distance, float up);

/** Edits of a curve as one undo step. An empty curve removes the automation. */
void setCurve (Workspace&, const AutomationKey&, std::vector<AutomationPoint>);
}
