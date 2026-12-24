#pragma once

#include "model/MusicalKey.h"
#include "ui/notes/NoteMotion.h"
#include "ui/support/ShownNotes.h"
#include "ui/support/Snap.h"
#include <array>
#include <vector>

namespace daw::ui
{
/** The pitches of the note grid from top to bottom. Folding hides the ones outside the key,
    except those that are in use. */
class PitchRows
{
public:
    static constexpr int smallest = 8, largest = 28, usual = 14, low = 12, fewest = 24;
    int height = usual;
    bool isHeightChosen = false;            // by the user, who keeps it from then on

    /** The usual height, or a lower one where that would show too few rows. */
    void fitHeight (int space)              { if (! isHeightChosen) height = space < fewest * usual ? low : usual; }

    PitchRows()     { rebuild ({}, {}); }

    void rebuild (const std::optional<MusicalKey>& onlyKey, const std::vector<int>& alwaysShown)
    {
        list.clear();
        places.fill (-1);

        for (int pitch = 127; pitch >= 0; --pitch)
            if (! onlyKey || onlyKey->contains (pitch) || std::find (alwaysShown.begin(), alwaysShown.end(), pitch) != alwaysShown.end())
            {
                places[(std::size_t) pitch] = (int) list.size();
                list.push_back (pitch);
            }
    }

    const std::vector<int>& pitches() const     { return list; }
    int totalHeight() const                     { return (int) list.size() * height; }
    int rowOf (int pitch) const                 { return places[(std::size_t) pitch]; }     // from the top, or -1
    bool isShown (int pitch) const              { return rowOf (pitch) >= 0; }
    int yOf (int pitch) const                   { return rowOf (pitch) * height; }

    int pitchAt (int y) const
    {
        return list[(std::size_t) std::clamp (y < 0 ? 0 : y / height, 0, (int) list.size() - 1)];
    }

    /** The pitch this many rows higher, so that a folded grid moves notes along the scale. */
    int above (int pitch, int rows) const
    {
        if (! isShown (pitch)) return std::clamp (pitch + rows, 0, 127);
        return list[(std::size_t) std::clamp (rowOf (pitch) - rows, 0, (int) list.size() - 1)];
    }

private:
    std::vector<int> list;
    std::array<int, 128> places {};
};

/** The tools of the note editor, in the order of their buttons. */
enum class NoteTool { draw, paint, pointer, slice };

/** What the note editor shows and how it is looked at, and what its next note will be like. */
struct NotesState
{
    explicit NotesState (const Workspace& w) : shown (w) {}

    ShownNotes shown;
    NoteMotion motion;
    NoteTool tool = NoteTool::draw;
    TimeAxis axis { 40.0, 0.0 };
    PitchRows rows;
    double scrollY = 0.0;
    Ticks grid = adaptiveGrid;
    std::optional<MusicalKey> key;
    bool isFolded = false, showsGhosts = true;
    Ticks nextLength = notation::ticksPerBeat / 4;
    int nextVelocity = 100;
    int pointedPitch = -1;                      // of the note that a press would add; its key lights
    bool playsNotes = true;                     // sounds them while they are written and moved

    int top() const                             { return (int) std::lround (scrollY); }     // drawn on whole pixels
    Ticks step (Ticks bar) const                { return gridAt (grid, axis, bar, notation::ticksPerBeat / 8); }

    static constexpr double finest = 2.0, coarsest = 800.0;
};
}
