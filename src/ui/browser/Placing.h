#pragma once

#include "ui/browser/BrowserItem.h"
#include "ui/support/Workspace.h"

/** Scripts that put sounds, devices and presets into the project. Each is one undo step. With
    several items the first goes where it is meant to, and each of the others on a new track. */
namespace daw::ui::placing
{
/** Files as items, as far as they are audio. */
BrowserItems itemsFrom (const juce::StringArray& paths);
bool isAudio (const juce::String& path);

/** The track plays the sound or instrument from now on, or gets the effect. A group has no
    instrument, so it gets a track that does. */
std::optional<juce::String> onTrack (const Workspace&, int track, const BrowserItems&);

/** New tracks that play the items, in a group if one is given. Nothing for effects. */
std::optional<juce::String> onNewTracks (const Workspace&, const BrowserItems&, int group = 0);

/** Audio clips at a time on a track, or on a new one if that is 0. Nothing if there is
    anything else among the items, or the track is a group. */
std::optional<juce::String> asClips (const Workspace&, int track, Ticks at, const BrowserItems&);

/** How long the clip of a sound will be, as far as that is known, or 0. */
Ticks clipLength (const Workspace&, const BrowserItem&);
}
