#pragma once

#include "commands/TrackSound.h"
#include "ui/library/LibraryItem.h"
#include "ui/support/Workspace.h"

/** What happens when something from the library is dropped or added. One function decides it for every view, for
    what is shown while dragging and for what is done. */
namespace daw::ui::placing
{
struct Place
{
    enum class Where
    {
        below,                                  // between the rows, or under the last one: `track` is the one above, 0 for the end
        header,                                 // on a track's name
        lane,                                   // on a track's timeline, at `at`
        steps,                                  // on a row of Steps
        chain,                                  // among the effects of a track, behind the device `after`, or in front for 0
        device                                  // on a device, or as in `chain` if that has no use for it
    };

    Where where = Where::below;
    int track = 0;                              // masterChannel only for chains
    Ticks at = -1;                              // of a clip that lands; before 0 for the bar at the playhead
    int device = 0, after = 0;
    int drums = 0;                              // where new rows of Steps go: the group or kit of its clip
};

struct Plan
{
    juce::String words;                         // what happens, or why nothing does
    juce::String label, script;                 // no script if it can't go there
    enum class Shape { none, line, row, clip } shape = Shape::none;      // what shows where: a new row, the row itself, or a clip
    Ticks start = 0, length = 0;                // of the clip

    bool isPossible() const                     { return script.isNotEmpty(); }
};

/** With several items the first goes where it is meant to, and each of the others on a new track. */
Plan plan (const Workspace&, const LibraryItems&, const Place&);

/** The plan where a view shows it: on the row, in the gap below it, or as the clip that lands. */
Drop toDrop (const Plan&, juce::Rectangle<int> row, juce::Rectangle<int> gap, juce::Rectangle<int> clip = {});

/** Files as items, as far as they have to do with sound. Those that can't be used say why. */
LibraryItems itemsFrom (const juce::StringArray& paths);
bool canPlace (const juce::String& path);
bool isRecognized (const juce::String& path);           // also sound in a form that isn't read here

/** What to tell people about the items that can't be used. Empty if all can. */
juce::String problemWith (const LibraryItems&);

/** How long the clip of an audio file will be. While its beats aren't found yet, what its name and length tell. */
Ticks clipLength (const Workspace&, const LibraryItem&, Ticks at);

/** The bar at the playhead, where things go that are added without a place. */
Ticks barAtPlayhead (const Workspace&);

/** The track that single drums join without being told where: the selected one if it plays drums, else the only
    one that does. 0 without one, or if several could be meant. */
int drumsFor (const Workspace&);

/** The track that a new one goes below when this one is selected. Among drums that is their group, as the clip of
    a group covers what is in it. */
int aboveNew (const Workspace&, int track);

int lastDeviceOn (const Workspace&, int channel);

commands::TrackKind kindOf (const Workspace&, int track);
}
