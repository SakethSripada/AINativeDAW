#include "ui/shell/layout/Solver.h"

namespace daw::ui::layout
{
namespace
{
constexpr ViewInfo infos[] {
    { "song",      "Song",              480, 170, 700, 420, Side::top },
    { "steps",     "Steps",             480, 170, 560, 320, Side::bottom },
    { "notes",     "Piano roll",        480, 220, 640, 320, Side::bottom },
    { "sound",     "Sound and effects", 300, 220, 560, 320, Side::bottom },
    { "mixer",     "Mixer",             330, 260, 560, 320, Side::bottom },
    { "library",   "Library",           180, 200, 280, 320, Side::left },
    { "proposals", "Proposals",         240, 200, 268, 320, Side::right },
    { "history",   "History",           240, 160, 268, 320, Side::right },
};

constexpr int libraryNeeds = 1500;      // the width of a window in which the library is open at first
constexpr double lowerPart = 0.55;      // of the height, for the editors
constexpr int lowestPart = 356, highestPart = 520;      // the lowest shows a device whole, with a bar to scroll its chain

/** Drops empty nodes, replaces a row of one by what is in it, and joins a row inside a row. */
void tidyNode (Node& n)
{
    if (n.kind == Node::Kind::tabs)
    {
        n.current = juce::jlimit (0, juce::jmax (0, (int) n.views.size() - 1), n.current);
        if (n.contains (View::song)) n.isFolded = false;
        return;
    }

    for (auto& c : n.children) tidyNode (c);
    std::erase_if (n.children, [] (const Node& c) { return c.isEmpty(); });

    std::vector<Node> next;
    for (auto& c : n.children)
    {
        if (c.kind == n.kind) for (auto& inner : c.children) next.push_back (std::move (inner));
        else                  next.push_back (std::move (c));
    }
    n.children = std::move (next);

    if (n.children.size() == 1)
    {
        auto only = std::move (n.children.front());
        only.size = n.size;
        n = std::move (only);
    }
    else if (n.children.empty())
    {
        const int size = n.size;
        n = {};
        n.size = size;
    }
}

/** Puts a node beside the group with a view. */
bool insertBeside (Node& n, View anchor, Side side, Node&& added)
{
    if (n.kind == Node::Kind::tabs)
    {
        if (! n.contains (anchor)) return false;
        Node split;
        split.kind = isRowSide (side) ? Node::Kind::row : Node::Kind::column;
        split.size = n.size;
        auto old = std::move (n);
        const auto& usual = infoOf (old.front());
        old.size = ! added.contains (View::song) ? 0 : isRowSide (side) ? usual.usualWidth : usual.usualHeight;
        split.children.push_back (std::move (old));
        split.children.insert (isBefore (side) ? split.children.begin() : split.children.end(), std::move (added));
        n = std::move (split);
        return true;
    }

    const bool isAlong = (n.kind == Node::Kind::row) == isRowSide (side);
    for (std::size_t i = 0; i < n.children.size(); ++i)
    {
        auto& c = n.children[i];
        if (! c.contains (anchor)) continue;
        if (! isAlong || c.kind != Node::Kind::tabs) return insertBeside (c, anchor, side, std::move (added));

        // The neighbor gives the room, so that nothing else moves. The song takes what is left instead.
        const auto least = smallestSize (c);
        if (c.size > 0 && ! added.contains (View::song)) c.size = juce::jmax (isRowSide (side) ? least.x : least.y, c.size - added.size - gutter);
        n.children.insert (n.children.begin() + (std::ptrdiff_t) i + (isBefore (side) ? 0 : 1), std::move (added));
        return true;
    }
    return false;
}

/** The song above and a row of editors below, one of them in front, with a part of the height. */
Layout withEditors (juce::Rectangle<int> area, View front, double part, bool hasLibrary)
{
    Node editors;
    editors.views = { View::steps, View::notes, View::sound, View::mixer };
    editors.current = (int) (std::find (editors.views.begin(), editors.views.end(), front) - editors.views.begin());
    editors.size = juce::roundToInt (area.getHeight() * part);

    Node column;
    column.kind = Node::Kind::column;
    column.children = { Node::of (View::song), std::move (editors) };

    Layout l;
    const int width = infoOf (View::library).usualWidth;
    if (hasLibrary)
    {
        l.main.kind = Node::Kind::row;
        l.main.children = { Node::of (View::library, width), std::move (column) };
    }
    else
    {
        l.main = std::move (column);
        l.closed.push_back ({ View::library, { Place::Kind::edge, {}, Side::left, -1, width } });
    }

    l.closed.push_back ({ View::proposals, { Place::Kind::edge, {}, Side::right, -1, infoOf (View::proposals).usualWidth } });
    l.closed.push_back ({ View::history, { Place::Kind::tab, View::proposals, Side::right, 1 } });
    return l;
}
}

//==============================================================================
const ViewInfo& infoOf (View v)     { return infos[(std::size_t) v]; }

bool Node::contains (View v) const
{
    return std::find (views.begin(), views.end(), v) != views.end() || std::any_of (children.begin(), children.end(), [=] (auto& c) { return c.contains (v); });
}

int usualHeight (juce::Rectangle<int> area)     { return juce::jlimit (lowestPart, highestPart, juce::roundToInt (area.getHeight() * lowerPart)); }

Layout Layout::usual (juce::Rectangle<int> area)
{
    auto l = withEditors (area, View::steps, lowerPart, area.getWidth() + 2 * gutter >= libraryNeeds);
    l.group (View::steps)->size = usualHeight (area);
    return l;
}

Layout Layout::writing (juce::Rectangle<int> area)          { return withEditors (area, View::notes, 0.7, false); }
Layout Layout::mixing (juce::Rectangle<int> area)           { return withEditors (area, View::mixer, 0.62, false); }
Layout Layout::soundDesign (juce::Rectangle<int> area)      { return withEditors (area, View::sound, 0.6, true); }

bool hasSameGroups (const Node& a, const Node& b)
{
    return a.kind == b.kind && std::is_permutation (a.views.begin(), a.views.end(), b.views.begin(), b.views.end())
        && std::equal (a.children.begin(), a.children.end(), b.children.begin(), b.children.end(), hasSameGroups);
}

Node* Layout::group (View v)
{
    Node* found = nullptr;
    visitGroups (main, [&] (Node& g) { if (g.contains (v)) found = &g; });
    return found;
}

bool Layout::isInFront (View v) const
{
    if (maximized) return *maximized == v;
    const auto* g = group (v);
    return g != nullptr && ! g->isFolded && g->front() == v;
}

std::vector<View> Layout::openViews() const
{
    std::vector<View> list;
    for (int i = 0; i < numViews; ++i) if (isOpen ((View) i)) list.push_back ((View) i);
    return list;
}

Place Layout::placeOf (View v) const
{
    for (auto& c : closed) if (c.view == v) return c.home;

    Place p;
    const auto* g = group (v);
    if (g == nullptr) { p.side = infoOf (v).home; return p; }

    if (g->views.size() > 1)
    {
        const auto at = std::find (g->views.begin(), g->views.end(), v) - g->views.begin();
        p.anchor = g->views[at > 0 ? (std::size_t) at - 1 : 1];
        p.index = (int) at;
        return p;
    }

    p.kind = Place::Kind::edge;
    if (&main == g) return p;

    // The row or column that it is in.
    const Node* parent = &main;
    const auto indexIn = [=] (const Node& n) { return (int) (std::find_if (n.children.begin(), n.children.end(), [=] (auto& c) { return c.contains (v); }) - n.children.begin()); };
    int index = indexIn (*parent);
    while (&parent->children[(std::size_t) index] != g)
    {
        parent = &parent->children[(std::size_t) index];
        index = indexIn (*parent);
    }

    const bool isRow = parent->kind == Node::Kind::row, isFirst = index == 0, isLast = index + 1 == (int) parent->children.size();
    p.size = g->size;
    p.side = isRow ? (isFirst ? Side::left : Side::right) : (isFirst ? Side::top : Side::bottom);
    if (parent != &main || ! (isFirst || isLast)) p.kind = Place::Kind::beside;
    const auto* neighbor = &parent->children[(std::size_t) (isFirst ? 1 : index - 1)];
    while (neighbor->kind != Node::Kind::tabs) neighbor = &neighbor->children.front();
    p.anchor = neighbor->views.front();
    return p;
}

void Layout::tidy()
{
    tidyNode (main);
    if (! main.isAllFolded()) return;

    // With nothing open there would be only an empty window, so the one that matters most opens.
    Node* first = nullptr;
    const auto rank = [] (const Node& g) { return *std::min_element (g.views.begin(), g.views.end()); };
    visitGroups (main, [&] (Node& g) { if (! g.views.empty() && (first == nullptr || rank (g) < rank (*first))) first = &g; });
    if (first != nullptr) first->isFolded = false;
}

void Layout::put (Node added, const Place& p)
{
    const auto& info = infoOf (added.front());
    added.isFolded = false;

    if (auto* g = p.kind == Place::Kind::tab && p.anchor ? group (*p.anchor) : nullptr)
    {
        const int at = p.index < 0 ? (int) g->views.size() : juce::jmin (p.index, (int) g->views.size());
        g->views.insert (g->views.begin() + at, added.views.begin(), added.views.end());
        g->current = at + added.current;
        g->isFolded = false;
        return;
    }

    const auto side = p.kind == Place::Kind::tab ? info.home : p.side;
    added.size = added.contains (View::song) ? 0 : p.size >= 0 ? p.size : isRowSide (side) ? info.usualWidth : info.usualHeight;
    if (p.kind == Place::Kind::beside && p.anchor && insertBeside (main, *p.anchor, side, Node (added))) return;

    const auto kind = isRowSide (side) ? Node::Kind::row : Node::Kind::column;
    if (main.kind != kind)
    {
        Node outer;
        outer.kind = kind;
        outer.children.push_back (std::move (main));
        main = std::move (outer);
    }
    main.children.insert (isBefore (side) ? main.children.begin() : main.children.end(), std::move (added));
}

OwnWindow& Layout::window (View v)
{
    for (auto& w : windows) if (w.view == v) return w;
    return windows.emplace_back (OwnWindow { v, {} });
}

bool Layout::isInWindow (View v) const      { return std::any_of (windows.begin(), windows.end(), [=] (auto& w) { return w.view == v && w.isDetached && w.isOpen; }); }
bool Layout::isDetached (View v) const      { return std::any_of (windows.begin(), windows.end(), [=] (auto& w) { return w.view == v && w.isDetached; }); }

bool Layout::detach (View v)
{
    close (v);
    if (isOpen (v)) return false;
    auto& w = window (v);
    w.isDetached = w.isOpen = true;
    return true;
}

void Layout::dock (View v)
{
    auto& w = window (v);
    w.isDetached = w.isOpen = false;
    open (v);
}

void Layout::open (View v)
{
    if (isDetached (v)) { window (v).isOpen = true; return; }

    // Something maximized gives its place to a tab beside it, and otherwise steps back.
    if (maximized && *maximized != v)
    {
        if (group (*maximized)->contains (v)) maximized = v; else maximized.reset();
    }

    if (auto* g = group (v))
    {
        g->current = (int) (std::find (g->views.begin(), g->views.end(), v) - g->views.begin());
        g->isFolded = false;
        return;
    }

    put (Node::of (v), takeHome (v));
    std::erase_if (closed, [=] (auto& c) { return c.view == v; });
    tidy();
}

/** Where a closed view opens now. Its neighbor may be closed by now, and that one's neighbor too. */
Place Layout::takeHome (View v)
{
    const auto isWaiting = [this] (const Place& p) { return p.kind != Place::Kind::edge && p.anchor && ! isOpen (*p.anchor); };
    auto home = placeOf (v);
    if (! isWaiting (home) && (home.kind == Place::Kind::edge || home.anchor)) return home;

    auto last = v;
    for (int i = 0; i < numViews && isWaiting (home); ++i)
    {
        last = *home.anchor;
        home = placeOf (last);
    }

    // It joins others of its kind before it makes a new group.
    if (home.kind != Place::Kind::tab || ! home.anchor || ! isOpen (*home.anchor))
        for (int i = 0; i < numViews; ++i)
            if (const auto mate = (View) i; mate != View::song && infoOf (mate).home == infoOf (v).home && isOpen (mate)) return { Place::Kind::tab, mate };

    // The place of the last neighbor is taken now, so that one comes back as a tab of this view.
    for (auto& c : closed) if (c.view == last && last != v) c.home = { Place::Kind::tab, v };
    return home;
}

void Layout::close (View v)
{
    if (isDetached (v)) { window (v).isOpen = false; return; }

    auto* g = group (v);
    if (g == nullptr || (&main == g && g->views.size() == 1)) return;
    const auto home = placeOf (v);
    const int at = (int) (std::find (g->views.begin(), g->views.end(), v) - g->views.begin());
    if (at < g->current || g->current == (int) g->views.size() - 1) g->current = juce::jmax (0, g->current - 1);
    g->views.erase (g->views.begin() + at);
    closed.push_back ({ v, home });
    if (maximized == v) maximized.reset();
    if (asked == v) asked.reset();
    tidy();
}

bool Layout::canFold (View v) const
{
    const auto* g = group (v);
    bool isAnotherOpen = false;
    visitGroups (main, [&] (const Node& other) { isAnotherOpen = isAnotherOpen || (&other != g && ! other.isFolded); });
    return g != nullptr && ! g->contains (View::song) && isAnotherOpen;
}

void Layout::fold (View v)
{
    if (! canFold (v)) return;
    auto* g = group (v);
    g->isFolded = true;
    if (maximized && g->contains (*maximized)) maximized.reset();
}

void Layout::maximize (View v, bool should)
{
    if (should) open (v);
    if (should && isDetached (v)) return;           // its window has that from the system
    maximized = should ? std::optional (v) : std::nullopt;
}

bool Layout::move (View v, Place p, bool wholeGroup)
{
    if (isDetached (v)) dock (v);
    if (! isOpen (v)) open (v);
    const auto* g = group (v);
    const bool takesAll = wholeGroup || g->views.size() == 1;
    if (takesAll && (g == &main || (p.kind != Place::Kind::edge && p.anchor && g->contains (*p.anchor)))) return false;

    auto next = *this;
    next.maximized.reset();
    auto& from = *next.group (v);
    Node moved;

    if (wholeGroup)
    {
        moved = from;
        from.views.clear();
    }
    else
    {
        // Among its own tabs, a place behind it moves up when it leaves.
        const int was = (int) (std::find (from.views.begin(), from.views.end(), v) - from.views.begin());
        if (p.kind == Place::Kind::tab && p.anchor && from.contains (*p.anchor) && p.index > was) --p.index;
        if (p.anchor == v && from.views.size() > 1) p.anchor = from.views[was > 0 ? (std::size_t) was - 1 : 1];
        moved = Node::of (v, from.views.size() == 1 ? from.size : 0);
        from.views.erase (from.views.begin() + was);
        from.current = juce::jlimit (0, juce::jmax (0, (int) from.views.size() - 1), from.current > was ? from.current - 1 : from.current);
    }

    next.put (std::move (moved), p);
    next.tidy();
    *this = std::move (next);
    return true;
}
}
