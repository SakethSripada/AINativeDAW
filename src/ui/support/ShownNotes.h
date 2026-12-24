#pragma once

#include "ui/support/NoteEdits.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
/** A pattern that gets longer because something is written behind its end, and the clip it is seen through, if
    that has to end later. Only the clip does where the pattern goes on behind it. */
struct Growth
{
    Ticks length = 0;
    int clip = 0;                       // 0 if no clip changes
    Ticks clipEnd = 0;                  // in the song
    juce::String text;                  // what that will do, to be said before it is done
};

/** Which notes an editor shows: those of one track in one pattern, seen through one clip of the song.

    update() is the only place where that is worked out. Until it is called again nothing changes it, so an
    editor never wanders off while the song plays. All parts of an editor ask here, and not the selection. */
class ShownNotes
{
public:
    explicit ShownNotes (const Workspace& w) : workspace (w) {}

    void update();

    int pattern() const                         { return patternNumber; }       // 0 for none, and so for the others
    int track() const                           { return trackNumber; }
    int clip() const                            { return clipNumber; }

    const PatternItem* item() const             { return workspace.scene.pattern (patternNumber); }
    const NoteList& notes() const;

    Ticks bar() const                           { return workspace.scene.barIn (patternNumber); }
    notation::BarMap bars() const               { return workspace.scene.barsIn (patternNumber); }
    Ticks length() const;

    /** Where the clip stops playing it: after the length if it repeats, and before it if the clip is shorter. */
    Ticks playedTo() const;
    Ticks end() const                           { return std::max (length(), playedTo()); }

    /** Whether something written at this time is in the pattern and sounds, in this clip or in another. */
    bool isPlayed (Ticks) const;

    /** What it takes to write at a time that isn't played yet. */
    Result<Growth> growthTo (Ticks) const;

    NoteKey keyOf (const Note& n) const         { return { patternNumber, trackNumber, n.start, n.pitch }; }
    std::vector<NoteKey> keysOf (const NoteList& list) const    { return edits::keysOf (list, patternNumber, trackNumber); }
    std::vector<NoteKey> selected() const       { return workspace.selection.notesIn (patternNumber, trackNumber); }
    bool isSelected (const Note& n) const       { return workspace.selection.hasNote (keyOf (n)); }

private:
    const Workspace& workspace;
    int patternNumber = 0, trackNumber = 0, clipNumber = 0;
};
}
