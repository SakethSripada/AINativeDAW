#pragma once

#include "engine/ReversedFiles.h"
#include "engine/StemTracks.h"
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

/** Renders a copy of the project into a file with 32 bits. The delay of devices is taken out, so that the file
    begins exactly where it was asked to. Made and deleted on the message thread. */
class TrackRenderJob
{
public:
    static Result<std::unique_ptr<TrackRenderJob>> create (const Project&, const TrackRenderRequest&);
    ~TrackRenderJob();

    /** Once. Any thread; the message loop has to run if it is another one than the message thread, which must
        be a juce::Thread that is told to exit before anything waits for it. */
    Result<RenderedTrack> run (const juce::File& destination, const std::atomic<bool>& isCanceled, std::atomic<float>& progress);

    /** The numbers of the tracks that have a part in it. */
    const std::vector<int>& involved() const        { return numbers; }

private:
    TrackRenderJob (std::unique_ptr<Project>, const TrackRenderRequest&, ReversedFiles);

    const TrackRenderRequest request;
    ReversedFiles reversed;                             // before the copy, which plays them
    const std::unique_ptr<Project> copy;
    std::unique_ptr<te::Edit::ScopedRenderStatus> renderStatus;
    std::vector<te::Track*> targets;
    std::vector<int> numbers;
    std::unique_ptr<StemTracks> stems;

    te::TimePosition timeOf (notation::Ticks) const;
};

/** The same before returning, for what may wait. Message thread. */
Result<RenderedTrack> renderTracks (const Project&, const TrackRenderRequest&, const juce::File& destination);
}
