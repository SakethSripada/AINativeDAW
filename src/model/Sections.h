#pragma once

#include "model/Project.h"

/** The named parts of a song, such as Intro and Hook. A section lasts until the next one
    starts, so they can't overlap and only their starts are stored. */
namespace daw::sections
{
using notation::Ticks;

struct Section
{
    int number = 0;
    std::string name;
    Ticks start = 0, end = 0;       // the last one ends with the song, on a bar line
};

/** In song order. */
std::vector<Section> all (const Project&);
std::optional<Section> find (const Project&, int number);

/** Fails if another section starts there. */
Result<Ref> add (Project&, const std::string& name, Ticks start);
void setName (Project&, int number, const std::string& name);
Status setStart (Project&, int number, Ticks start);
void remove (Project&, int number);

/** Where the last clip ends. */
Ticks endOfSong (const Project&);
}
