#pragma once

#include "model/Project.h"

namespace daw
{
/** The sound card, or the reason why there is none. */
struct AudioDeviceStatus
{
    juce::String name, problem;         // problem is empty while sound works
    double sampleRate = 0, latencyMs = 0, load = 0;
    int blockSize = 0;
};

/** Opens the system's default output. Inputs stay closed until something records. */
void openAudioDevice (te::Engine&);
AudioDeviceStatus audioDeviceStatus (te::Engine&);
}
