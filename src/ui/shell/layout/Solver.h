#pragma once

#include "ui/shell/layout/Layout.h"

/** From the tree to rectangles. The song takes the room that is left, so making the window wider
    makes the song wider and nothing else. */
namespace daw::ui::layout
{
struct Placed
{
    View front;                         // the chosen tab; identifies the group
    juce::Rectangle<int> area;          // with the row of tabs
    bool isFolded = false, isUpright = false;       // an upright strip stands at a side
};

struct Edge                             // between two neighbors, to drag
{
    std::vector<int> path;              // to the row or column
    int index = 0;                      // of the child before it
    bool isUpright = false;
    juce::Rectangle<int> area;
};

struct Solved
{
    std::vector<Placed> groups;
    std::vector<Edge> edges;
    bool fits = true;                   // nothing is smaller than it should be

    const Placed* groupOf (const Node& root, View) const;
};

juce::Point<int> smallestSize (const Node&);
Solved solve (const Node& root, juce::Rectangle<int> area);

/** Moves an edge as far as it can go, pushing what is behind the neighbor once that is at its
    smallest. Pulled far beyond that, the neighbor folds; pulled away from a folded one, it opens. */
void moveEdge (Node& root, juce::Rectangle<int> area, const Edge&, int by);

/** Gives what is beside an edge its usual size, on the side away from the song. */
void resetEdge (Node& root, juce::Rectangle<int> area, const Edge&);

/** Of the editors below the song, for the height of the views. */
int usualHeight (juce::Rectangle<int> area);

/** Writes the sizes that are seen into the tree. Done before a change by the user, so that what
    is not part of the change keeps its size, and a closed view its place. */
void settle (Node& root, juce::Rectangle<int> area);
}
