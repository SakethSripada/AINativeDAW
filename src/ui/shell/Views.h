#pragma once

#include "ui/shell/Layouts.h"
#include "ui/shell/layout/Solver.h"
#include "ui/support/Pane.h"
#include "ui/theme/Icons.h"

namespace daw::ui
{
/** The views of the open project and where they are. Everything that opens, closes or moves one
    asks here; what shows them listens. The panes live as long as the project and only change
    their parents, so they keep their scroll position, zoom and selection. */
class Views
{
public:
    explicit Views (Layouts&);

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void viewsChanged (bool shouldGlide) = 0;
        virtual void viewTitleChanged (View) {}
    };

    void addListener (Listener* l)              { listeners.add (l); }
    void removeListener (Listener* l)           { listeners.remove (l); }

    /** All of them are added before the first size. A view without a pane can't be opened. */
    void add (View, std::unique_ptr<Pane>);
    Pane* pane (View v) const                   { return panes[(std::size_t) v].get(); }
    bool has (View v) const                     { return pane (v) != nullptr; }
    std::optional<View> viewOf (const Pane*) const;

    const juce::String& title (View v) const    { return titles[(std::size_t) v]; }
    void setTitle (View, const juce::String&);
    static Icon iconOf (View);
    static Action actionOf (View);              // opens it

    //==============================================================================
    const layout::Layout& layout() const        { return now; }
    const layout::Solved& solved() const        { return shown; }
    const layout::Node& root() const            { return tree; }        // what is solved: all, or only what is maximized
    bool isOpen (View v) const                  { return now.isOpen (v); }
    bool isInFront (View) const;                // can be seen, in the main window or one of its own
    bool isInWindow (View v) const              { return now.isInWindow (v); }
    bool isMaximized() const                    { return now.maximized.has_value(); }
    std::vector<View> inFront() const;          // from left to right and top to bottom

    /** The room for the views. */
    void setArea (juce::Rectangle<int>);
    juce::Rectangle<int> area() const           { return room; }

    /** From now on the layout only changes by hand. Until then the usual one follows the size of the window. */
    void keep()                                 { layouts.setCurrent (now); }

    void open (View);
    void close (View);
    void fold (View);
    void maximize (View, bool);
    void move (View, const layout::Place&, bool wholeGroup);

    /** Into a window of its own, at a place on the screen or where it was the last time, and back. */
    void detach (View, juce::Rectangle<int> bounds = {});
    void dock (View v)                          { bring (v, [=] (auto& l) { l.dock (v); }); }
    bool canDetach (View v) const               { auto l = now; return has (v) && l.detach (v); }
    juce::Rectangle<int> windowBounds (View) const;
    void setWindowBounds (View, juce::Rectangle<int>);      // it was moved by hand, so nobody is told
    /** Any other change, or several as one. */
    void change (const std::function<void (layout::Layout&)>&, bool shouldGlide = true);

    //==============================================================================
    Layouts& kept()                             { return layouts; }
    void choose (const juce::String& name);
    void saveAs (const juce::String& name);
    void reset()                                { choose (layouts.chosen()); }

private:
    Layouts& layouts;
    juce::ListenerList<Listener> listeners;
    std::array<std::unique_ptr<Pane>, numViews> panes;
    std::array<juce::String, numViews> titles;
    layout::Layout now;
    layout::Node tree;
    layout::Solved shown;
    juce::Rectangle<int> room;

    void set (layout::Layout, bool shouldGlide);
    void solve();
    void bring (View, const std::function<void (layout::Layout&)>&);
};
}
