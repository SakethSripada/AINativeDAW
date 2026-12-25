#pragma once

#include "ui/support/Destination.h"
#include "ui/theme/Theme.h"
#include <algorithm>
#include <optional>
#include <string>
#include <vector>

/** Where the views are: a plain value with no component in it, so everything here runs in a test.
    Copying it is cheap, and a preview is made by changing a copy. */
namespace daw::ui::layout
{
enum class Side { left, right, top, bottom };

struct ViewInfo
{
    const char* name;                   // in the text; never changes once released
    const char* title;
    int smallestWidth, smallestHeight;  // of the view without its tabs
    int usualWidth, usualHeight;        // when it is put at a side
    Side home;                          // for a view that has never been open
};
const ViewInfo& infoOf (View);

inline constexpr int gutter = size::gutter, tabRow = size::header;

/** A group of tabs, or a row or column of other nodes. */
struct Node
{
    enum class Kind { tabs, row, column };

    Kind kind = Kind::tabs;
    int size = 0;                       // wished for along the parent; 0 takes what the others leave

    std::vector<View> views;            // of tabs
    int current = 0;
    bool isFolded = false;              // only the row of tabs is left

    std::vector<Node> children;         // of a row or column: at least two, and never of its own kind

    bool operator== (const Node&) const = default;
    static Node of (View v, int size = 0)   { Node n; n.views = { v }; n.size = size; return n; }
    bool contains (View) const;
    bool isEmpty() const                    { return views.empty() && children.empty(); }
    /** Nothing but rows of tabs is left of it. */
    bool isAllFolded() const                { return children.empty() ? isFolded : std::all_of (children.begin(), children.end(), [] (auto& c) { return c.isAllFolded(); }); }
    View front() const                      { return views[(std::size_t) current]; }

    /** The song by itself has its name in its own toolbar, which leaves the height of a row to the tracks. */
    int tabsHeight() const                  { return views.size() == 1 && views.front() == View::song ? 0 : tabRow; }
};

/** A place to put a view: beside or among the tabs of the group with another view, or along a
    whole side of the window. It names a view and not a position in the tree, so it stays right
    when the tree is tidied and can be saved. */
struct Place
{
    enum class Kind { tab, beside, edge };

    Kind kind = Kind::tab;
    std::optional<View> anchor;         // for tab and beside
    Side side = Side::right;
    int index = -1;                     // among the tabs; -1 for the end
    int size = -1;                      // -1 for the usual one, 0 for what the others leave

    bool operator== (const Place&) const = default;
};

struct Closed
{
    View view;
    Place home;                         // where it opens again
    bool operator== (const Closed&) const = default;
};

/** A view that was taken out of the main window. While it is detached, opening it opens its window. */
struct OwnWindow
{
    View view;
    juce::Rectangle<int> bounds;        // on the screen, also of the last time once it is docked again. Empty before it was shown
    bool isDetached = false, isOpen = false;
    bool operator== (const OwnWindow&) const = default;
};

/** Every view is in one place: in the tree or closed. One that is detached is closed as far as the tree goes. */
struct Layout
{
    Node main;
    std::vector<Closed> closed;
    std::vector<OwnWindow> windows;
    std::optional<View> maximized;      // covers the window; the tree stays as it is
    std::optional<View> asked;          // where not all have room, the others fold before this one. Not saved

    bool operator== (const Layout&) const = default;

    /** The layouts that come with the program, worked out for the area of the views. */
    static Layout usual (juce::Rectangle<int> area);
    static Layout writing (juce::Rectangle<int> area);
    static Layout mixing (juce::Rectangle<int> area);
    static Layout soundDesign (juce::Rectangle<int> area);

    static std::optional<Layout> parse (const std::string&);        // nothing if any of it is wrong
    std::string toText() const;

    bool isOpen (View v) const          { return main.contains (v); }      // in the main window
    bool isInWindow (View) const;       // in one of its own
    bool isDetached (View) const;       // has one, open or not
    bool isInFront (View) const;        // can be seen: the chosen tab of a group that isn't folded

    /** Makes a view visible wherever it lives. */
    void open (View);
    void close (View);
    /** Gives a view a window of its own. False for the last one of the main window. */
    bool detach (View);
    /** Brings it back to where it was in the main window. */
    void dock (View);
    OwnWindow& window (View);           // its state, made if there is none

    /** Moves a view, or its whole group. False if the window would be left empty, or it is there already. */
    bool move (View, Place, bool wholeGroup = false);
    /** The song never folds, since it is what takes the room, and neither does the last group that is open. */
    bool canFold (View) const;
    /** Leaves only the tabs, until open(). */
    void fold (View);
    /** Covers the window with a view, or ends that. */
    void maximize (View, bool);

    Node* group (View);
    const Node* group (View v) const    { return const_cast<Layout*> (this)->group (v); }
    std::vector<View> openViews() const;
    Place placeOf (View) const;         // where it is, or would open; in words that still mean something once it is gone

private:
    Place takeHome (View);
    void put (Node, const Place&);
    void tidy();
};

/** Visits every group of tabs, from left to right and top to bottom. */
template <class NodeType, class Visit>
void visitGroups (NodeType& n, Visit&& visit)
{
    if (n.kind == Node::Kind::tabs) return visit (n);
    for (auto& c : n.children) visitGroups (c, visit);
}

/** Whether the same views are together at the same places, whatever their sizes and which of them can be seen. */
bool hasSameGroups (const Node&, const Node&);

inline bool isRowSide (Side s)          { return s == Side::left || s == Side::right; }
inline bool isBefore (Side s)           { return s == Side::left || s == Side::top; }
}
