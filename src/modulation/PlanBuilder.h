#pragma once

#include "modulation/Modulator.h"

namespace daw::modulation
{
struct BuiltPlan
{
    std::unique_ptr<const Plan> plan;
    std::vector<te::EditItemID> modulators;     // those it depends on
    std::vector<te::EditItemID> followers;      // those among them that listen
    bool dependsOnNotes = false;
};

/** Copies what the value of a modulator depends on. Message thread. */
BuiltPlan buildPlan (Modulator&);

/** The notes of a track, or of all tracks in a group, in order. */
std::vector<SongNote> songNotes (te::Track&);
}
