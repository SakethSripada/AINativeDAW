#pragma once

#include "library/Catalog.h"
#include "library/SoundKinds.h"
#include "library/SoundSearch.h"
#include "ui/support/Destination.h"
#include <juce_graphics/juce_graphics.h>

namespace daw::ui
{
/** Something that can be heard or placed: from the library, or a file from outside. */
struct LibraryItem
{
    enum class Kind { catalog, audio, midi };

    Kind kind = Kind::audio;
    juce::String name;
    library::SoundEntry entry;                  // of the catalog: a sound, an effect or a plugin

    // Of a file. A MIDI file has only the first two.
    juce::File file;
    juce::String problem;                       // why it can't be used, if it is known
    library::SoundFacts facts;
    double seconds = 0;                         // 0 if it isn't known yet
    juce::Range<double> part;                   // seconds; empty for the whole file
    bool isSynced = false;                      // brought to the song's tempo and key when it is placed as a clip

    /** What decides where it can go. */
    enum class Role { instrument, kit, drum, loop, effect, notes };
    Role role() const;

    /** What the user's favorites and recent sounds know it by. */
    std::string id() const                      { return kind == Kind::catalog ? entry.id : file.getFullPathName().toStdString(); }

    static LibraryItem of (library::SoundEntry);
    static LibraryItem of (const library::Sound&);
    static LibraryItem of (const juce::File&);
};

using LibraryItems = std::vector<LibraryItem>;

/** What a drag carries, in the form that JUCE's drags have. */
struct DraggedItems final : juce::ReferenceCountedObject
{
    explicit DraggedItems (LibraryItems i) : items (std::move (i)) {}
    const LibraryItems items;

    static const LibraryItems* in (const juce::var& v)
    {
        const auto* dragged = dynamic_cast<const DraggedItems*> (v.getObject());
        return dragged != nullptr ? &dragged->items : nullptr;
    }
};

/** What would happen if items were let go at a place. */
struct Drop
{
    juce::Rectangle<int> area;                  // outlined while the pointer is there: a row, the gap between two, or the clip that lands
    juce::String hint;                          // says it in words: "Dark Pad replaces Soft Night Piano, notes stay"
    juce::String label;                         // of the undo step: "Add Dark Pad"
    juce::String script;                        // empty where it can't go; the hint then says why
    bool isLine = false;                        // the area is a gap
    bool staysInView = false;                   // what was added opens in a window of its own, not in place of this view
};

/** A view that things from the library can be dropped on. */
struct DropReceiver
{
    virtual ~DropReceiver() = default;

    /** Nothing where there is nothing to say either. */
    virtual std::optional<Drop> dropAt (juce::Point<int>, const LibraryItems&) = 0;

    /** A strip that means a new track, in sight for as long as something is dragged. */
    virtual juce::Rectangle<int> newTrackStrip() const      { return {}; }
};
}
