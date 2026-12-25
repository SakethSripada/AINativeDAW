#pragma once

#include "ui/shell/ViewGroup.h"
#include "ui/shell/layout/DropTarget.h"
#include "ui/support/FrameClock.h"

namespace daw::ui
{
/** Shows the views of a window where the layout has them, and lets them be moved: tabs are
    dragged to other places, and the gaps between groups to other sizes. */
class LayoutHost final : public juce::Component, private Views::Listener, private FrameClock::Client
{
public:
    LayoutHost (Views&, FrameClock&);
    ~LayoutHost() override;

    /** A view was chosen or moved and should get the keyboard. */
    std::function<void (View)> onChosen;
    /** While a view is dragged the window takes the keyboard, so that Escape reaches cancelDrag. */
    std::function<void()> onDragStarted;

    /** The group that shows a view or has it as a tab. */
    ViewGroup* groupOf (View) const;
    void setFocused (View);

    bool isDragging() const                     { return drag.has_value(); }
    /** A view or an edge is in the hand. */
    bool isBusy() const;
    /** Leaves everything as it was before a view or an edge was taken. False if there is none in the hand. */
    bool cancelDrag();
    const layout::DropTarget* dropTarget() const        { return drag && drag->target ? &*drag->target : nullptr; }

    /** The gaps that can be dragged, in the order of the layout. */
    std::vector<juce::Component*> edges() const;

    void paint (juce::Graphics& g) override     { g.fillAll (color::ground); }
    void resized() override;

private:
    /** The gap between two groups. */
    struct EdgeBar final : public juce::Component, public HintSource
    {
        explicit EdgeBar (LayoutHost& h) : host (h) { setOpaque (true); }
        void show (const layout::Edge&);

        void paint (juce::Graphics&) override;
        void mouseEnter (const juce::MouseEvent&) override      { repaint(); }
        void mouseExit (const juce::MouseEvent&) override       { repaint(); }
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;

        void apply();
        /** Puts it back to where it was taken. */
        bool cancel();

        LayoutHost& host;
        layout::Edge edge;
        layout::Layout before;                  // where the drag began, so that it comes back over the same way
        layout::Layout latest;                  // what the drag has made of it
        std::optional<int> pulledTo;            // not applied yet
        bool isHeld = false;
    };

    /** Over everything while a view is dragged: the place that it would get, and a small picture of it at the pointer. */
    struct Guide final : public juce::Component
    {
        Guide()                                 { setInterceptsMouseClicks (false, false); }
        void show (juce::Rectangle<int> place, const juce::String& words, juce::Point<int> pointer);
        void paint (juce::Graphics&) override;
        juce::Rectangle<int> pictureArea() const;

        juce::Rectangle<int> place;
        juce::String words, name;
        juce::Point<int> pointer;
        juce::Image picture;
    };

    struct Drag
    {
        View view;
        bool wholeGroup;
        layout::Layout before;
        juce::Point<int> pointer;
        std::optional<layout::DropTarget> target;
    };

    Views& views;
    FrameClock& clock;
    motion::Steps steps;
    std::vector<std::unique_ptr<ViewGroup>> groups;     // those not in use are kept hidden, because one of them may be handling the mouse
    std::vector<std::unique_ptr<EdgeBar>> bars;
    Guide guide;
    std::optional<Drag> drag;
    View covered = View::song;                          // was in front before the last press on a tab
    bool isCalledOff = false;                           // until the button is let go
    View focused = View::song;

    void apply (bool shouldGlide);
    ViewGroup& groupFor (const layout::Placed&, const layout::Node&, const std::vector<ViewGroup*>& taken);
    void begin (View, bool wholeGroup, juce::Point<int>);
    void dragTo (View, bool wholeGroup, juce::Point<int>);
    void findTarget();
    /** The window that a drop there would open, because it is outside of this one. */
    std::optional<juce::Rectangle<int>> newWindowAt (juce::Point<int>) const;
    void drop();
    void endDrag();
    juce::Image pictureOf (View) const;

    void viewsChanged (bool shouldGlide) override;
    void viewTitleChanged (View) override;
    void frame (double seconds) override;
};
}
