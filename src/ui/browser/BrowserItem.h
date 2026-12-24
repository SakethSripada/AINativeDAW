#pragma once

#include "library/SoundSearch.h"
#include <juce_graphics/juce_graphics.h>

namespace daw::ui
{
/** Something that can be heard or placed: from the browser, or a file from outside. */
struct BrowserItem
{
    enum class Kind { sound, device, preset, midi };

    Kind kind = Kind::sound;
    juce::String name;

    // Of a sound; a MIDI file has only the first.
    juce::File file;
    library::SoundFacts facts;
    double seconds = 0;                         // 0 if it isn't known yet
    juce::Range<double> part;                   // seconds; empty for the whole file
    bool isSynced = false;                      // brought to the song's tempo and key when it is placed as a clip

    // Of a device or preset.
    std::string device;                         // the device's type, or what tells a plugin from all others
    bool isInstrument = false;
};

using BrowserItems = std::vector<BrowserItem>;

/** What a drag carries, in the form that JUCE's drags have. */
struct DraggedItems final : juce::ReferenceCountedObject
{
    explicit DraggedItems (BrowserItems i) : items (std::move (i)) {}
    const BrowserItems items;

    static const BrowserItems* in (const juce::var& v)
    {
        const auto* dragged = dynamic_cast<const DraggedItems*> (v.getObject());
        return dragged != nullptr ? &dragged->items : nullptr;
    }
};

/** What dropping something on a track's header or step row does, in words. */
inline juce::String describeUse (const BrowserItem& item, const juce::String& track, bool isGroup)
{
    const bool isEffect = item.kind != BrowserItem::Kind::sound && ! item.isInstrument;
    return isEffect || isGroup ? "Add " + item.name + " to " + track : "Play " + track + " with " + item.name;
}

/** What would happen if items were let go at a place. */
struct Drop
{
    juce::Rectangle<int> area;                  // outlined while the pointer is there
    juce::String hint;                          // says it in words, and names the undo step
    juce::String script;
};

/** A view that things from the browser can be dropped on. */
struct DropReceiver
{
    virtual ~DropReceiver() = default;

    /** Nothing where these items can't go. */
    virtual std::optional<Drop> dropAt (juce::Point<int>, const BrowserItems&) = 0;
};
}
