#pragma once

#include "model/Project.h"
#include <atomic>

namespace daw
{
/** What to turn into sound, and where to listen. */
struct TrackRenderRequest
{
    std::vector<int> tracks;                            // audio tracks and groups, together in one file
    std::vector<int> clips {};                          // only these, if there are any; also muted ones
    notation::Ticks from = 0, to = 0;

    enum class Tap
    {
        clips,                                          // what audio clips play, before any device
        devices,                                        // after the devices of the track, before its fader
        mix                                             // as heard in the mix, without the devices and the fader of the master
    };

    Tap tap = Tap::devices;
    bool ringsOut = true;                               // goes on until it is silent
    double sampleRate = 48000;
};

struct RenderedTrack
{
    double seconds = 0;
    float peak = 0;                                     // as a factor; 0 for silence
};

/** Renders a copy of the project into a file with 32 bits, before returning. The delay of devices is taken out,
    so that the file begins exactly where it was asked to. Message thread. */
Result<RenderedTrack> renderTracks (const Project&, const TrackRenderRequest&, const juce::File& destination);
}
