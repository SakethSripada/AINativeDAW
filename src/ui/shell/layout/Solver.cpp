#include "ui/shell/layout/Solver.h"
#include <algorithm>
#include <numeric>

namespace daw::ui::layout
{
namespace
{
constexpr int foldAfter = 70, openAfter = 24;       // how far an edge is pulled beyond the smallest size, or away from a folded group

int along (juce::Point<int> p, bool isRow)              { return isRow ? p.x : p.y; }
int lengthOf (juce::Rectangle<int> r, bool isRow)       { return isRow ? r.getWidth() : r.getHeight(); }
bool canFold (const Node& n)                            { return n.kind == Node::Kind::tabs && ! n.contains (View::song); }
int sum (const std::vector<int>& v)                     { return std::accumulate (v.begin(), v.end(), 0); }

/** What takes the room that is left: the song, or else what has no size of its own. */
std::vector<bool> flexible (const Node& n, const std::vector<bool>& folded)
{
    const auto count = n.children.size();
    std::vector<bool> is (count);

    const auto mark = [&] (auto&& test)
    {
        for (std::size_t i = 0; i < count; ++i) is[i] = ! folded[i] && test (n.children[i]);
        return std::find (is.begin(), is.end(), true) != is.end();
    };

    if (! mark ([] (auto& c) { return c.contains (View::song); }) && ! mark ([] (auto& c) { return c.size == 0; })) mark ([] (auto&) { return true; });
    return is;
}

struct Lengths
{
    std::vector<int> sizes, least;
    std::vector<bool> folded;
};

/** Shares a length among the children of a row or column, of which at least one is open. */
Lengths share (const Node& n, int length)
{
    const bool isRow = n.kind == Node::Kind::row;
    const auto count = n.children.size();
    length -= gutter * ((int) count - 1);
    Lengths out;
    auto& [sizes, least, folded] = out;

    for (auto& c : n.children)
    {
        folded.push_back (c.isAllFolded());
        least.push_back (folded.back() ? tabRow : along (smallestSize (c), isRow));
    }

    const auto flex = flexible (n, folded);
    sizes.resize (count);
    int fixed = 0, flexLeast = 0, weights = 0;

    for (std::size_t i = 0; i < count; ++i)
    {
        sizes[i] = folded[i] ? tabRow : std::max (least[i], n.children[i].size);
        if (flex[i]) { flexLeast += least[i]; weights += std::max (1, n.children[i].size); }
        else fixed += sizes[i];
    }

    // Those with a size give way before the flexible ones get smaller than they may be.
    if (const int missing = fixed + flexLeast - length; missing > 0)
    {
        int slack = 0;
        for (std::size_t i = 0; i < count; ++i) if (! flex[i]) slack += sizes[i] - least[i];
        const double part = slack > 0 ? std::min (1.0, missing / (double) slack) : 0.0;
        fixed = 0;
        for (std::size_t i = 0; i < count; ++i)
            if (! flex[i])
            {
                sizes[i] -= juce::roundToInt ((sizes[i] - least[i]) * part);
                fixed += sizes[i];
            }
    }

    const int left = std::max (0, length - fixed);
    if (flexLeast > left)
    {
        // No room at all, so everything gets a part.
        const double part = length / (double) std::max (1, sum (least));
        for (std::size_t i = 0; i < count; ++i) sizes[i] = (int) (least[i] * part);
        return out;
    }

    int given = 0, last = -1;
    for (std::size_t i = 0; i < count; ++i)
        if (flex[i])
        {
            sizes[i] = std::max (least[i], (int) (left * (std::max (1, n.children[i].size) / (double) weights)));
            given += sizes[i];
            last = (int) i;
        }

    // The smallest sizes may have asked for more than their part.
    for (std::size_t i = 0; i < count && given > left; ++i)
        if (flex[i])
        {
            const int less = std::min (given - left, sizes[i] - least[i]);
            sizes[i] -= less;
            given -= less;
        }

    sizes[(std::size_t) last] += left - given;
    return out;
}

/** Goes through the children of a row or column with the part of the area that each gets, and what is between it and the next. */
template <class Visit>
void divide (const Node& n, juce::Rectangle<int> area, const Lengths& lengths, Visit&& visit)
{
    const bool isRow = n.kind == Node::Kind::row;
    for (std::size_t i = 0; i < n.children.size(); ++i)
    {
        const auto part = isRow ? area.removeFromLeft (lengths.sizes[i]) : area.removeFromTop (lengths.sizes[i]);
        visit (i, part, isRow ? area.removeFromLeft (gutter) : area.removeFromTop (gutter));
    }
}

/** What is folded as a whole is one strip as high or wide as a row of tabs, with its groups one after another. */
void placeFolded (const Node& n, juce::Rectangle<int> area, bool isUpright, Solved& out)
{
    std::vector<const Node*> groups;
    int tabs = 0;
    visitGroups (n, [&] (const Node& g) { groups.push_back (&g); tabs += (int) g.views.size(); });
    const int length = lengthOf (area, ! isUpright) - gutter * ((int) groups.size() - 1);

    for (auto* g : groups)
    {
        const int part = g == groups.back() ? lengthOf (area, ! isUpright) : length * (int) g->views.size() / tabs;
        out.groups.push_back ({ g->front(), isUpright ? area.removeFromTop (part) : area.removeFromLeft (part), true, isUpright });
        if (isUpright) area.removeFromTop (gutter); else area.removeFromLeft (gutter);
    }
}

void solveInto (const Node& n, juce::Rectangle<int> area, std::vector<int>& path, bool isUpright, Solved& out)
{
    if (n.isAllFolded()) return placeFolded (n, area, isUpright, out);
    if (n.kind == Node::Kind::tabs) return out.groups.push_back ({ n.front(), area, false, isUpright });

    const bool isRow = n.kind == Node::Kind::row;
    const auto lengths = share (n, lengthOf (area, isRow));
    divide (n, area, lengths, [&] (std::size_t i, juce::Rectangle<int> part, juce::Rectangle<int> between)
    {
        path.push_back ((int) i);
        solveInto (n.children[i], part, path, isRow, out);
        path.pop_back();
        if (i + 1 < n.children.size() && ! (lengths.folded[i] && lengths.folded[i + 1])) out.edges.push_back ({ path, (int) i, isRow, between });
    });
}

/** The tree with those folded that have no room. */
Node withRoom (Node root, juce::Rectangle<int> area, std::optional<View> asked)
{
    if (fits (root, area)) return root;
    std::vector<Node*> order;                           // the first folds first
    visitGroups (root, [&] (Node& g) { if (! g.isFolded && ! g.contains (View::song)) order.push_back (&g); });
    const auto rank = [&] (const Node* g) { return asked && g->contains (*asked) ? -1 : (int) *std::max_element (g->views.begin(), g->views.end()); };
    std::sort (order.begin(), order.end(), [&] (auto* a, auto* b) { return rank (a) > rank (b); });
    if (! order.empty()) order.pop_back();              // one stays open in any case

    std::size_t count = 0;
    while (count < order.size() && ! fits (root, area)) order[count++]->isFolded = true;

    // Only width may be missing, say. What didn't help opens again, beginning with what matters most.
    while (count-- > 0)
    {
        order[count]->isFolded = false;
        if (! fits (root, area)) order[count]->isFolded = true;
    }
    return root;
}

/** The row or column of an edge, and the area that it got. */
std::pair<const Node*, juce::Rectangle<int>> find (const Node& root, juce::Rectangle<int> area, const std::vector<int>& path)
{
    auto* n = &root;
    for (int step : path)
    {
        auto next = area;
        divide (*n, area, share (*n, lengthOf (area, n->kind == Node::Kind::row)), [&] (std::size_t i, juce::Rectangle<int> part, auto) { if ((int) i == step) next = part; });
        area = next;
        n = &n->children[(std::size_t) step];
    }
    return { n, area };
}

Node& nodeAt (Node& root, const std::vector<int>& path)
{
    auto* n = &root;
    for (int step : path) n = &n->children[(std::size_t) step];
    return *n;
}

void unfold (Node& n)       { visitGroups (n, [] (Node& g) { g.isFolded = false; }); }

void settleInto (Node& n, const Node& seen, juce::Rectangle<int> area)
{
    if (n.kind == Node::Kind::tabs || seen.isAllFolded()) return;
    const bool isRow = n.kind == Node::Kind::row;
    const auto lengths = share (seen, lengthOf (area, isRow));
    divide (seen, area, lengths, [&] (std::size_t i, juce::Rectangle<int> part, auto)
    {
        settleInto (n.children[i], seen.children[i], part);
        if (! lengths.folded[i]) n.children[i].size = lengthOf (part, isRow);
    });
}

View firstViewOf (const Node& n)
{
    std::optional<View> first;
    visitGroups (n, [&] (const Node& g) { if (! first) first = g.front(); });
    return *first;
}
}

//==============================================================================
juce::Point<int> smallestSize (const Node& n)
{
    juce::Point<int> size;

    // Every tab counts, so that nothing jumps when another one is chosen.
    if (n.kind == Node::Kind::tabs)
    {
        for (auto v : n.views) size = { std::max (size.x, infoOf (v).smallestWidth), std::max (size.y, infoOf (v).smallestHeight) };
        return { size.x, size.y + n.tabsHeight() };
    }

    const bool isRow = n.kind == Node::Kind::row;
    for (auto& c : n.children)
    {
        auto s = smallestSize (c);
        if (c.isAllFolded()) s = isRow ? juce::Point<int> (tabRow, 0) : juce::Point<int> (0, tabRow);
        size = isRow ? juce::Point<int> (size.x + s.x, std::max (size.y, s.y)) : juce::Point<int> (std::max (size.x, s.x), size.y + s.y);
    }
    (isRow ? size.x : size.y) += gutter * ((int) n.children.size() - 1);
    return size;
}

bool fits (const Node& n, juce::Rectangle<int> area)
{
    const auto least = smallestSize (n);
    return least.x <= area.getWidth() && least.y <= area.getHeight();
}

Solved solve (const Node& root, juce::Rectangle<int> area, std::optional<View> asked)
{
    Solved out;
    std::vector<int> path;
    solveInto (withRoom (root, area, asked), area, path, false, out);
    return out;
}

void ask (Layout& l, View v, juce::Rectangle<int> area)
{
    if (const auto solved = solve (l.main, area, l.asked); solved.groupOf (l.main, v)->isFolded) l.asked = v;
}

const Placed* Solved::groupOf (const Node& root, View v) const
{
    std::optional<View> front;
    visitGroups (root, [&] (const Node& g) { if (g.contains (v)) front = g.front(); });
    for (auto& p : groups) if (p.front == front) return &p;
    return nullptr;
}

void moveEdge (Layout& l, juce::Rectangle<int> area, const Edge& edge, int by)
{
    if (by == 0) return;
    const auto root = withRoom (l.main, area, l.asked);
    const auto [seen, own] = find (root, area, edge.path);
    auto& n = nodeAt (l.main, edge.path);
    auto [sizes, least, folded] = share (*seen, lengthOf (own, n.kind == Node::Kind::row));
    const int count = (int) sizes.size(), step = by > 0 ? 1 : -1, taker = by > 0 ? edge.index : edge.index + 1;

    if (folded[(std::size_t) taker])
    {
        if (std::abs (by) < openAfter) return;
        auto& c = n.children[(std::size_t) taker];
        if (! c.isAllFolded()) { l.asked = firstViewOf (c); return; }       // it only had no room
        folded[(std::size_t) taker] = false;
        unfold (c);
    }

    // What is ahead gives, the nearest first; the one behind takes it.
    int wanted = std::abs (by), got = 0;
    for (int i = taker + step; i >= 0 && i < count && wanted > 0; i += step)
    {
        const int give = std::min (wanted, std::max (0, sizes[(std::size_t) i] - least[(std::size_t) i]));
        sizes[(std::size_t) i] -= give;
        got += give;
        wanted -= give;
    }

    if (wanted > foldAfter && ! seen->children[(std::size_t) taker].isAllFolded())
    {
        for (int i = taker + step; i >= 0 && i < count; i += step)
        {
            auto& c = n.children[(std::size_t) i];
            if (folded[(std::size_t) i] || ! canFold (c)) continue;
            c.isFolded = folded[(std::size_t) i] = true;                    // it keeps the size it had for when it opens
            got += sizes[(std::size_t) i] - tabRow;
            break;
        }
    }

    sizes[(std::size_t) taker] += got;
    for (std::size_t i = 0; i < sizes.size(); ++i) if (! folded[i]) n.children[i].size = sizes[i];
}

void resetEdge (Layout& l, juce::Rectangle<int> area, const Edge& edge)
{
    settle (l, area);
    auto& n = nodeAt (l.main, edge.path);
    auto& before = n.children[(std::size_t) edge.index];
    auto& c = before.contains (View::song) ? n.children[(std::size_t) edge.index + 1] : before;
    const auto& usual = infoOf (firstViewOf (c));
    c.size = n.kind == Node::Kind::row ? usual.usualWidth : usual.home == Side::bottom ? usualHeight (area) : usual.usualHeight;
    if (c.isAllFolded()) unfold (c);
}

void settle (Layout& l, juce::Rectangle<int> area)      { settleInto (l.main, withRoom (l.main, area, l.asked), area); }
}
