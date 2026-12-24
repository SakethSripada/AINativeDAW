#pragma once

#include "dsp/stretch/Recording.h"
#include "dsp/stretch/TimeMap.h"
#include <functional>
#include <vector>

namespace daw::dsp
{
/** What a recording is, which decides how it is stretched best. */
enum class Material
{
    drums,                                              // attacks stay as they are, and only what rings is stretched
    voice,                                              // waves keep their shape, and the pitch moves without the formants
    song                                                // everything together: tones and hits are stretched apart from each other
};

struct StretchSettings
{
    Material material = Material::song;
    TimeMap map { {} };                                 // in frames at the recording's rate
    std::int64_t frames = 0;                            // of the result
    double semitones = 0;                               // changes the pitch and not the time
    std::vector<double> attacks;                        // frames of the recording, in order; drums and songs need them
};

/** Stretches a recording and gives the result in pieces. For background threads; the recording is read a
    little at a time. Ends early, with false, if `add` returns false. */
bool stretch (Recording&, const StretchSettings&, const std::function<bool (const float* const* channels, int count)>& add);
}
