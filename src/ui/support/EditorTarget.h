#pragma once

#include "ui/support/PickerRequest.h"
#include "ui/support/Scene.h"

namespace daw::ui
{
/** A clip that the editors offer where a track has none: it only becomes part of the
    project with the first note. The scene knows it and its pattern as newNumber until then. */
struct NewClip
{
    int track = 0;                          // for a drum, the group whose drums share their clips
    Ticks start = 0, length = 0, loop = 0;  // the loop is the length of its pattern
    bool isDrums = false;
    Ticks bar = 0;                          // of the meter it was made in

    Ticks end() const                       { return start + length; }
    bool operator== (const NewClip&) const = default;
};

/** What the editors show. It is worked out when a track or clip is selected, and nothing else changes it
    while its clip is there: not the playhead, however long the song plays. */
struct EditorTarget
{
    int track = 0;
    std::optional<DrumRow> drum {};         // the row of Steps that is meant, if the track is a drum
    int clip = 0, pattern = 0;              // 0 for none, and newNumber for both of a new clip. Audio has no pattern
    std::optional<NewClip> added {};

    bool operator== (const EditorTarget&) const = default;
};

/** Whether a track is played by hits: one that is drums, or a row of a group of drums, whatever it plays. */
bool isDrums (const Project&, int track);

/** Of the clips that are meant, the one at the playhead, or else the nearest. Null if there is none. */
const ClipItem* nearestClip (const Scene&, Ticks playhead, const std::function<bool (const ClipItem&)>& isMeant);

/** Where a new clip on a track goes and how long it is. Nothing if the track plays no notes.

    It starts with the range that the song goes around, if that was set by hand, or else with the section at
    `at`, or else with the last eighth bar before it. It goes on to the end of that, but ends with the song
    and before the next clip. If something is there already it goes behind that. */
std::optional<NewClip> newClipFor (const Project&, const Scene&, int track, Ticks at, std::optional<TimeRange> loop);
}
