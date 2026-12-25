#pragma once

#include "engine/Transport.h"
#include "ui/support/Workspace.h"
#include <array>

namespace daw::ui
{
/** How loud a finished song is meant to be, and the highest true peak it may have. */
struct LoudnessTarget
{
    const char* id;
    const char* name;
    float loudness, truePeak;                       // LUFS over the whole song, and decibels
};

inline const std::array<LoudnessTarget, 4>& loudnessTargets()
{
    static constexpr std::array<LoudnessTarget, 4> targets
    {{
        { "streaming", "Streaming", -14.0f, -1.0f },
        { "loud",      "Loud",      -9.0f,  -1.0f },
        { "club",      "Club",      -7.0f,  -0.5f },
        { "broadcast", "Broadcast", -23.0f, -1.0f }
    }};
    return targets;
}

/** What is missing of an equalizer, a compressor, tape and a limiter on the master, in this order. Empty if all are there. */
juce::String masteringScript (const Scene&, const LoudnessTarget&);
void addMasteringChain (Workspace&, const LoudnessTarget&);

/** Sets the limiter, or below it the master's fader, so that a song that was measured at this loudness comes out at the target. */
void matchLoudness (Workspace&, const LoudnessTarget&, float measured);

/** What the loudness of the output depends on after the mix. Once it is another, what was measured no longer counts. */
std::vector<double> masterSettings (const Workspace&);

/** Whether enough has been heard to go by. */
inline bool isMeasured (const Transport::Loudness& l)     { return l.integrated > -60.0f; }
}
