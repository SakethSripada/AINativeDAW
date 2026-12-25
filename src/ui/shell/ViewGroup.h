#pragma once

#include "ui/controls/TabStrip.h"
#include "ui/shell/Views.h"
#include "ui/support/Motion.h"

namespace daw::ui
{
/** A sheet of the window: a row of tabs and the view of the chosen one. The song by itself has no
    row of tabs, and its name in its own toolbar takes the part of one. */
class ViewGroup final : public juce::Component
{
public:
    /** What the window does with its gestures. A drag is of one view or of all of them. */
    struct Host
    {
        std::function<void (View)> choose;
        std::function<void (View, bool wholeGroup, const juce::MouseEvent&)> drag;
        std::function<void()> drop;
    };

    ViewGroup (Views&, Host);

    void show (const layout::Node&, const layout::Placed&);
    void updateTitles();
    void setPaneHasFocus (bool f)               { strip.setPaneHasFocus (f); }

    bool holds (View) const;
    View front() const                          { return node.front(); }
    TabStrip& tabs()                            { return strip; }

    /** Goes to a place, at once or in a moment. The view has its final size from the start, or the larger one it comes from, and is cut off meanwhile. */
    void place (juce::Rectangle<int>, bool shouldGlide);
    void step (double seconds);
    juce::Rectangle<int> target() const         { return goal; }

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics& g) override     { drawSheetCorners (g, getLocalBounds()); }
    void resized() override;

private:
    /** Lies over the name of a view without tabs, and over the caption beside them. Like the empty part of the row it stands for the whole group. */
    struct TitleHandle final : public juce::Component, public HintSource
    {
        explicit TitleHandle (ViewGroup& g) : group (g)     { setTitle ("Name of the view"); }
        void mouseDown (const juce::MouseEvent& e) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseDoubleClick (const juce::MouseEvent&) override;
        Hint hintAt (juce::Point<int>, juce::ModifierKeys) override;
        ViewGroup& group;
        bool isDragging = false;
    };

    /** All that it draws and offers, apart from its place. */
    struct State
    {
        std::vector<View> views;
        int current = 0;
        bool isFolded = false, isUpright = false, canFold = false, isMaximized = false, isAtLeft = false;
        bool operator== (const State&) const = default;
    };

    Views& views;
    Host host;
    layout::Node node;
    State state;
    TabStrip strip { {} };
    TitleHandle title { *this };
    Button maximize { "Maximize", Icon::maximize }, window { "Open in its own window", Icon::openWindow }, fold { "Hide the view", Icon::panelBottom };

    juce::Rectangle<int> goal;
    juce::Point<int> contentSize;
    std::array<motion::Glide, 4> sides;         // left, top, right, bottom

    View viewAt (int tab) const                 { return tab >= 0 ? node.views[(std::size_t) tab] : node.front(); }
    int tabsHeight() const                      { return state.isFolded ? layout::tabRow : node.tabsHeight(); }
    juce::Rectangle<int> captionArea() const;
    void toggleMaximized (View);
    void showMenu (View);
};
}
