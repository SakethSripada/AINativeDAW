#pragma once

#include "devices/DevicePlugin.h"

namespace daw::commands
{
/** A copy of a note effect with the same settings, which nobody is playing through. With automation it has
    the values of this moment, otherwise those that the user has set. */
std::unique_ptr<dsp::Processor> copyForNotes (const devices::DevicePlugin&, const dsp::Setup&, bool withAutomation);

/** Sends notes through note effects one after the other, away from the audio thread, and gives back what
    comes out of the last. They have to be prepared for the setup's block size. Offsets of the events count
    from the start of all of it, and every note that comes out has its end within `numSamples`. */
std::vector<dsp::NoteEvent> runNoteEffects (std::span<dsp::Processor* const>, std::span<const dsp::NoteEvent>,
                                            const dsp::Setup&, dsp::Transport start, int numSamples);
}
