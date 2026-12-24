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
    bool fits = true;
};

/** Shares a length among the children of a row or column. */
Lengths share (const Node& n, int length)
{
    const bool isRow = n.kind == Node::Kind::row;
    const auto count = n.children.size();
    length -= gutter * ((int) count - 1);
    Lengths out;
    auto& [sizes, least, folded, fits] = out;

    for (auto& c : n.children)
    {
        folded.push_back (c.isFolded);
        least.push_back (c.isFolded ? tabRow : along (smallestSize (c), isRow));
    }

    // Without room for all, the side panels fold first, then the editors. Never the song.
    // This isn't written into the tree, so they open again when the window grows.
    while (sum (least) > length)
    {
        fits = false;
        int best = -1, bestRank = -1;
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto& c = n.children[i];
            if (folded[i] || ! canFold (c)) continue;
            const int rank = (int) *std::max_element (c.views.begin(), c.views.end());
            if (rank > bestRank) { best = (int) i; bestRank = rank; }
        }
        if (best < 0) break;
        folded[(std::size_t) best] = true;
        least[(std::size_t) best] = tabRow;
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

    // With all of them folded, the last strip takes the rest.
    sizes[last >= 0 ? (std::size_t) last : count - 1] += left - given;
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

void solveInto (const Node& n, juce::Rectangle<int> area, std::vector<int>& path, bool isFolded, bool isUpright, Solved& out)
{
    if (n.kind == Node::Kind::tabs)
    {
        out.groups.push_back ({ n.front(), area, isFolded, isUpright });
        const auto least = smallestSize (n);
        if (! isFolded && (area.getWidth() < least.x || area.getHeight() < least.y)) out.fits = false;
        return;
    }

    const bool isRow = n.kind == Node::Kind::row;
    const auto lengths = share (n, lengthOf (area, isRow));
    out.fits = out.fits && lengths.fits;

    divide (n, area, lengths, [&] (std::size_t i, juce::Rectangle<int> part, juce::Rectangle<int> between)
    {
        path.push_back ((int) i);
        solveInto (n.children[i], part, path, lengths.folded[i], isRow, out);
        path.pop_back();
        if (i + 1 < n.children.size() && ! (lengths.folded[i] && lengths.folded[i + 1])) out.edges.push_back ({ path, (int) i, isRow, between });
    });
}

/** The row or column of an edge, and the area that it got. */
std::pair<Node*, juce::Rectangle<int>> find (Node& root, juce::Rectangle<int> area, const std::vector<int>& path)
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
        if (c.isFolded) s = isRow ? juce::Point<int> (tabRow, 0) : juce::Point<int> (0, tabRow);
        size = isRow ? juce::Point<int> (size.x + s.x, std::max (size.y, s.y)) : juce::Point<int> (std::max (size.x, s.x), size.y + s.y);
    }
    (isRow ? size.x : size.y) += gutter * ((int) n.children.size() - 1);
    return size;
}

Solved solve (const Node& root, juce::Rectangle<int> area)
{
    Solved out;
    std::vector<int> path;
    solveInto (root, area, path, false, false, out);
    return out;
}

const Placed* Solved::groupOf (const Node& root, View v) const
{
    std::optional<View> front;
    visitGroups (root, [&] (const Node& g) { if (g.contains (v)) front = g.front(); });
    for (auto& p : groups) if (p.front == front) return &p;
    return nullptr;
}

void moveEdge (Node& root, juce::Rectangle<int> area, const Edge& edge, int by)
{
    if (by == 0) return;
    const auto [n, own] = find (root, area, edge.path);
    const bool isRow = n->kind == Node::Kind::row;
    auto [sizes, least, folded, fits] = share (*n, lengthOf (own, isRow));
    const int count = (int) sizes.size(), step = by > 0 ? 1 : -1, taker = by > 0 ? edge.index : edge.index + 1;

    // What is ahead gives, the nearest first; the one behind takes it.
    int wanted = std::abs (by), got = 0;
    for (int i = taker + step; i >= 0 && i < count && wanted > 0; i += step)
    {
        const int give = std::min (wanted, std::max (0, sizes[(std::size_t) i] - least[(std::size_t) i]));
        sizes[(std::size_t) i] -= give;
        got += give;
        wanted -= give;
    }

    if (folded[(std::size_t) taker])
    {
        if (std::abs (by) < openAfter) return;
        folded[(std::size_t) taker] = false;
        n->children[(std::size_t) taker].isFolded = false;
    }
    else if (wanted > foldAfter)
    {
        for (int i = taker + step; i >= 0 && i < count; i += step)
        {
            auto& c = n->children[(std::size_t) i];
            if (folded[(std::size_t) i] || ! canFold (c)) continue;
            c.isFolded = folded[(std::size_t) i] = true;                    // it keeps the size it had for when it opens
            got += sizes[(std::size_t) i] - tabRow;
            break;
        }
    }

    sizes[(std::size_t) taker] += got;
    for (std::size_t i = 0; i < sizes.size(); ++i) if (! folded[i]) n->children[i].size = sizes[i];
}

void resetEdge (Node& root, juce::Rectangle<int> area, const Edge& edge)
{
    auto& n = *find (root, area, edge.path).first;
    settle (root, area);
    auto& before = n.children[(std::size_t) edge.index];
    auto& c = before.contains (View::song) ? n.children[(std::size_t) edge.index + 1] : before;
    const auto& usual = infoOf (firstViewOf (c));
    c.size = n.kind == Node::Kind::row ? usual.usualWidth : usual.home == Side::bottom ? usualHeight (area) : usual.usualHeight;
    c.isFolded = false;
}

void settle (Node& n, juce::Rectangle<int> area)
{
    if (n.kind == Node::Kind::tabs) return;
    const auto lengths = share (n, lengthOf (area, n.kind == Node::Kind::row));
    divide (n, area, lengths, [&] (std::size_t i, juce::Rectangle<int> part, auto)
    {
        settle (n.children[i], part);
        if (! lengths.folded[i]) n.children[i].size = n.kind == Node::Kind::row ? part.getWidth() : part.getHeight();
    });
}
}
