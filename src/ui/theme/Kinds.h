#pragma once

#include "ui/theme/Icons.h"
#include <span>
#include <string_view>

namespace daw::ui
{
/** How a kind of sound looks wherever it is listed, and the first color of a track that plays it. */
struct KindLook
{
    std::string_view id, name;
    juce::Colour color;
    Icon icon;
};

/** The kinds of sounds in the order that people look for them. */
std::span<const KindLook> kindLooks();

/** What stands among the kinds without being one: favorites, recent, plugins, audio, empty and record. */
std::span<const KindLook> placeLooks();

/** A kind or a place by its id. A neutral look with a note for one that isn't known. */
const KindLook& kindLook (std::string_view id);
}
