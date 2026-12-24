#pragma once

#include "library/Presets.h"

namespace daw::ui
{
/** All presets, sorted the way people look for a sound: basses with basses, and in there the 808s together.
    The browser and the list on a track show the same order, and stepping goes through it. */
class PresetShelf
{
public:
    /** Reads what is there now. Takes a moment where recorded sounds have to be looked for, so keep it while a list is open. */
    PresetShelf();

    struct Entry
    {
        presets::Preset preset;
        juce::String name, detail;                      // the detail is its characters, or its device without any
        bool isInstrument = false;
        juce::String missing;                           // why it can't be used on this machine; empty if it can
    };

    struct Kind { juce::String name; std::vector<int> entries; };       // the name is empty for those without a kind

    struct Category
    {
        std::string id;
        juce::String name;
        bool isEffect = false;
        std::vector<Kind> kinds;
        int count = 0;

        std::vector<int> all() const;                   // of every kind, in order
    };

    static constexpr const char* own = "own";           // the id of the category with the user's, which comes first

    const std::vector<Entry>& entries() const           { return list; }
    const Entry& operator[] (int index) const           { return list[(std::size_t) index]; }
    const std::vector<Category>& categories() const     { return sorted; }
    const Category* category (std::string_view id) const;

    /** Those that fit, the best first and those that can't be used last. */
    std::vector<int> search (const juce::String& words) const;

    /** For when that finds nothing: those that as many of the words fit as possible. */
    std::vector<int> closest (const juce::String& words) const;

    /** The one to begin with where none was loaded: for this kind of device if there are any, and in the category
        that the name of the track asks for, or else the one that has most of them. -1 without any. */
    int startFor (std::string_view device, const juce::String& track, const std::function<bool (const Entry&)>& isAllowed) const;

    /** Where a preset is that was loaded into this kind of device, or -1. */
    int find (std::string_view device, std::string_view name) const;

    /** The usable one before or after a preset, in its category and going round at its ends. -1 if it is the only one.
        `isAllowed` says which can take its place. */
    int beside (int index, int step, const std::function<bool (const Entry&)>& isAllowed) const;

private:
    std::vector<Entry> list;
    std::vector<Category> sorted;

    static std::vector<int> sortedByFit (std::vector<std::pair<int, int>>);
};
}
