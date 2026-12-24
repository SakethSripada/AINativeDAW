#pragma once

#include "engine/Export.h"

namespace daw
{
/** Runs one export at a time, whoever asks for it. Work on the project goes on, and closing it
    doesn't stop the export. Message thread only. */
class Exporter
{
public:
    using Files = std::vector<juce::File>;

    /** The callback may come after the caller has gone; it isn't called if this is deleted. */
    Status start (const Project& project, const ExportOptions& options, std::function<void (const Result<Files>&)> done = {})
    {
        if (job != nullptr) return Error { "another export is still running" };
        auto next = Export::create (project, options);
        if (! next) return next.error();
        job = std::move (*next);
        last.reset();

        job->start ([this, done = std::move (done)] (const Status& status)
        {
            clippings = job->clipped();
            length = job->seconds();
            mixLoudness = job->loudness();
            missing = job->missingLoudness();
            isUnmeasured = job->lacksLoudness();
            last = status ? Result<Files> (job->files()) : Result<Files> (status.error());
            job.reset();
            if (done) done (*last);
        });

        return Ok {};
    }

    void cancel()                                       { if (job != nullptr) job->cancel(); }

    /** Cancels, and waits until it has. */
    void stop()                                         { job.reset(); }

    /** From 0 to 1, or nothing when no export is running. */
    std::optional<float> progress() const               { return job != nullptr ? std::optional (job->progress()) : std::nullopt; }
    const ExportOptions* running() const                { return job != nullptr ? &job->settings() : nullptr; }

    /** How the latest one ended, until the next starts. */
    const std::optional<Result<Files>>& latest() const  { return last; }

    /** Of that one. */
    const std::vector<Clipping>& clipped() const        { return clippings; }
    double seconds() const                              { return length; }
    std::optional<float> loudness() const               { return mixLoudness; }
    float missingLoudness() const                       { return missing; }
    bool lacksLoudness() const                          { return isUnmeasured; }

private:
    std::unique_ptr<Export> job;
    std::optional<Result<Files>> last;
    std::vector<Clipping> clippings;
    double length = 0;
    std::optional<float> mixLoudness;
    float missing = 0;
    bool isUnmeasured = false;
};
}
