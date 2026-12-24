#pragma once

#include "ui/browser/BrowserItem.h"
#include "ui/support/Workspace.h"

/** Scripts that put sounds, devices and presets into the project. Each is one undo step. With
    several items the first goes where it is meant to, and each of the others on a new track. */
namespace daw::ui::placing
{
/** Files as items, as far as they are audio or MIDI files. */
BrowserItems itemsFrom (const juce::StringArray& paths);
bool canPlace (const juce::String& path);

/** The track plays the sound or instrument from now on, or gets the effect. A group has no
    instrument, so it gets a track that does. */
std::optional<juce::String> onTrack (const Workspace&, int track, const BrowserItems&);

/** A sound goes into this sampler or slicer, or a preset into a device of its kind. Nothing for anything else. */
std::optional<juce::String> intoDevice (const Workspace&, int device, const BrowserItems&);

/** An effect goes behind `after`, or first if that is 0. Everything else as onTrack. Takes the master too. */
std::optional<juce::String> inChain (const Workspace&, int channel, int after, const BrowserItems&);

/** New tracks that play the items, in a group if one is given, or below another track. Nothing for effects. */
std::optional<juce::String> onNewTracks (const Workspace&, const BrowserItems&, int group = 0, int below = 0);

/** Clips of audio and MIDI files at a time on a track, or on new ones if that is 0. Nothing if there is
    anything else among the items, or the track is a group. */
std::optional<juce::String> asClips (const Workspace&, int track, Ticks at, const BrowserItems&, int below = 0);

/** Adds an item without being told where, and takes nothing away: a sound on a new track below the current one, or on
    that if it has none yet; a single drum with the other drums; an effect at the end of the current track. Nothing if
    that needs a track. */
std::optional<juce::String> anywhere (const Workspace&, const BrowserItem&);

/** Runs one of these as one undo step, and goes to what it made. False if it couldn't be done. */
bool run (Workspace&, const juce::String& label, const juce::String& script);

/** How long the clip of a sound will be, as far as that is known, or 0. */
Ticks clipLength (const Workspace&, const BrowserItem&, Ticks at);
}
