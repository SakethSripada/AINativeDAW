#pragma once

#include "library/PresetText.h"
#include <span>
#include <string_view>

/** The words that sort presets. A category says where a preset belongs, characters how it sounds and
    genres where it is used. They are fixed, so that a search finds everything there is. */
namespace daw::presets
{
struct Category
{
    std::string_view name;
    std::vector<std::string_view> kinds;                // "bell fm" is the kind fm of the category bell
    std::string_view title;                             // for a list of them: "Basses"
    bool isEffect = false;                              // changes a sound rather than makes one
};

const std::vector<Category>& categories();
std::span<const std::string_view> characters();
std::span<const std::string_view> genres();

/** A word of the files as people write it: "R&B" for rnb, "future bass" for futurebass. */
std::string_view shownWord (std::string_view word);

/** Null if the category or its kind isn't in the list. */
const Category* findCategory (std::string_view text);
std::string kindOf (const Preset&);                     // without the category
std::string categoryOf (const Preset&);                 // without the kind

/** What is wrong with a preset's category, characters or genres, naming the words there are.
    A preset without them is fine. */
Status checkWords (const Preset&);

/** How well a preset fits what someone is looking for; 0 if a word fits nowhere. Knows other names
    for a thing, such as "hihat" for a hat, and names of two words, such as "hip hop". A word can ask for one
    field only: "genre=trap". */
int fit (const Preset&, std::string_view query);

/** The same for when no preset has all the words: more for every word that fits than anything else counts. */
int partialFit (const Preset&, std::string_view query);
constexpr int perFittingWord = 1000;
}
