#pragma once

namespace daw::ui
{
/** The views that a window is made of. The last ones give way first when there is no room for all. */
enum class View { song, steps, notes, sound, mixer, library, proposals, history };
inline constexpr int numViews = 8;
}
