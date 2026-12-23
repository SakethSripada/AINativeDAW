#pragma once

#include "base/Result.h"
#include "notation/Notes.h"
#include <functional>

namespace daw::commands
{
using NoteFilter = std::function<bool (int channel, const notation::Note&)>;

/** Reads conditions such as "Hat, beat>=3, vel<30". All of them must hold. */
Result<NoteFilter> parseNoteFilter (const std::string&, const notation::NotesContext&);
}
