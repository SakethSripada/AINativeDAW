#pragma once

#include "model/Project.h"
#include <map>

/** How the song was last looked at and worked on. It is kept with the project, but isn't part of undo. */
namespace daw::songview
{
struct Settings
{
    notation::Ticks grid = -1;          // a distance, 0 for none, or below that the one that fits the zoom
    bool cutsBelow = true;              // whether a clip that is put over others by hand cuts them
    bool movesAutomation = true;        // whether automation goes along with clips that are moved by hand
    std::map<int, bool> folded;         // by group, where that was chosen by hand

    bool operator== (const Settings&) const = default;
};

Settings read (const Project&);
void write (const Project&, const Settings&);
}
