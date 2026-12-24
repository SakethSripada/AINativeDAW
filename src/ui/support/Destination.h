#pragma once

#include "ui/support/Selection.h"

namespace daw::ui
{
/** The views that a window is made of. The last ones give way first when there is no room for all. */
enum class View { song, steps, notes, sound, mixer, library, proposals, history };
inline constexpr int numViews = 8;

/** A place to go to: a view, and what is to be seen in it. What is 0 or empty stays as it is.
    Whatever is named here is also selected, so that every other view shows it too. */
struct Destination
{
    View view = View::song;
    int track = 0, clip = 0, pattern = 0, device = 0;
    std::optional<TimeRange> range {};      // in the song, or for Steps and Notes in the pattern
    std::optional<int> pitch {};
};
}
