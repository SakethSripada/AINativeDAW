#pragma once

#include "audio/StretchedFile.h"
#include "model/Project.h"
#include <map>

namespace daw
{
/** Keeps what stretched clips sound like as files, so that playing them costs no more than playing any
    other clip and the best way of stretching may take its time. Until a file is there, the engine
    stretches while it plays.

    A file holds a stretch of the source around what is played, so moving, cutting or repeating a clip
    doesn't need another one. Message thread only, except where it says otherwise. */
class StretchedClips
{
public:
    /** What to play in place of the clip's own file, at its own speed. */
    struct Kept
    {
        juce::File file;
        te::TimeDuration offset;                        // from the start of the loop if there is one
        te::TimeRange loop;                             // empty without
    };

    explicit StretchedClips (juce::File f) : folder (std::move (f)) {}
    ~StretchedClips();

    /** Nothing if the clip has no stretcher or has to wait. Then the file is made in the background, and the
        playback of the clip's project is built again. */
    std::optional<Kept> find (te::WaveAudioClip&, bool isForRendering);

    /** Makes everything that is missing before a project is rendered. Any thread that may read the project. */
    void prepare (const te::Edit&, const std::atomic<bool>& isCanceled) const;

    int filesWaitedFor() const                          { return (int) jobs.size(); }

    /** What is there may take this much space. What wasn't used for longest goes first. */
    static constexpr juce::int64 mostBytes = 4'000'000'000;

private:
    struct Waiting { te::Edit::WeakRef edit; te::EditItemID clip; };
    struct Job { std::shared_ptr<std::atomic<bool>> isCanceled = std::make_shared<std::atomic<bool>> (false); std::vector<Waiting> waiting {}; };

    const juce::File folder;
    std::map<juce::String, Job> jobs;                   // by the key of the file; one that failed stays, so that it isn't tried again and again
    std::shared_ptr<bool> isAlive = std::make_shared<bool> (true);
    juce::ThreadPool pool { juce::ThreadPoolOptions().withNumberOfThreads (2).withThreadName ("Stretching").withDesiredThreadPriority (juce::Thread::Priority::low) };

    void finished (const juce::String& key);
    juce::File fileFor (const audio::StretchOrder& o) const     { return folder.getChildFile (o.key() + ".wav"); }
};
}
