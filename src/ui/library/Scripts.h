#pragma once

#include "ui/library/LibraryItem.h"
#include "ui/support/Workspace.h"

/** The lines of script that put things from the library into the project. The first track that they add is called
    track1 in them, the first clip clip1 and a device that isn't on a new track device1. */
namespace daw::ui::scripts
{
juce::String quoted (const juce::String&);
juce::String nameOf (int track);                                        // "t3", or "master"

/** Where new tracks go: below a track, or into a group. */
struct Spot { int after = 0, in = 0; };

/** A track that plays the sound, or one hit of a file by a sampler. */
juce::String newTrack (const LibraryItem&, Spot, int number = 1);
juce::String newDrum (const LibraryItem&, int drums);

/** The track plays it from now on in place of its first instrument. */
juce::String use (const Workspace&, const LibraryItem&, int track);

/** In place of this instrument of the track, or nothing if it can't be there. */
std::optional<juce::String> intoDevice (const Workspace&, const LibraryItem&, int device);

/** Behind `after`, or in front of the others if that is 0; without it to where it makes sense. */
juce::String addEffect (const LibraryItem&, int channel, std::optional<int> after = {});

/** A clip on a track, or on a new one if that is 0. */
juce::String clip (const Workspace&, const LibraryItem&, int track, Ticks at, Spot = {}, int number = 1);
juce::String notes (const Workspace&, const LibraryItem&, int track, Ticks at);
}
