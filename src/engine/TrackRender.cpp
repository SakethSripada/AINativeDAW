#include "TrackRender.h"
#include "audio/AudioFiles.h"
#include "devices/DevicePlugin.h"
#include "engine/EngineHost.h"
#include "engine/ProjectFile.h"
#include "model/AudioClips.h"

namespace daw
{
namespace
{
using Tap = TrackRenderRequest::Tap;

/** The tracks themselves, and for a group the ones in it. */
std::vector<te::Track*> audioTracksIn (const Project& project, const std::vector<int>& numbers)
{
    std::vector<te::Track*> tracks;
    const auto add = [&] (te::Track* t) { if (dynamic_cast<te::AudioTrack*> (t) != nullptr && std::ranges::find (tracks, t) == tracks.end()) tracks.push_back (t); };

    for (int number : numbers)
        if (auto* track = project.track (number))
        {
            add (track);
            for (auto* child : track->getAllSubTracks (true)) add (child);
        }

    return tracks;
}

/** At 0 dB and in the middle, whatever moved it. */
void makeNeutral (te::VolumeAndPanPlugin* fader)
{
    if (fader == nullptr) return;

    for (auto* parameter : { fader->volParam.get(), fader->panParam.get() })
    {
        for (auto* source : parameter->getModifiers()) parameter->removeModifier (*source);
        parameter->getCurve().clear (nullptr);
    }

    fader->volParam->setParameter (te::decibelsToVolumeFaderPosition (0.0f), juce::dontSendNotification);
    fader->panParam->setParameter (0.0f, juce::dontSendNotification);
}

/** Leaves the sound as it is before the fader of a track, or before its devices. */
void listenAt (const Project& copy, const std::vector<te::Track*>& targets, Tap tap)
{
    const auto refOf = [] (const te::Track& track) { return Ref { Kind::track, Project::numberOf (track.state) }; };
    makeNeutral (copy.edit().getMasterVolumePlugin().get());
    if (tap == Tap::mix) return;

    for (auto* target : targets)
    {
        makeNeutral (copy.volumeOf (refOf (*target)));
        if (tap == Tap::clips) for (auto* device : copy.devicesOn (refOf (*target))) device->setEnabled (false);

        for (auto* group = target->getParentFolderTrack(); group != nullptr; group = group->getParentFolderTrack())
        {
            makeNeutral (copy.volumeOf (refOf (*group)));
            for (auto* device : copy.devicesOn (refOf (*group))) device->setEnabled (false);
        }
    }
}

/** Only what was asked for is heard on the tracks, also if the song mutes it. */
void keepClips (const Project& copy, const std::vector<te::Track*>& targets, const TrackRenderRequest& request, te::TimePosition end)
{
    for (auto* target : targets)
    {
        target->setMute (false);
        target->setSolo (false);
        for (auto* group = target->getParentFolderTrack(); group != nullptr; group = group->getParentFolderTrack()) group->setMute (false);
        auto& track = dynamic_cast<te::AudioTrack&> (*target);

        for (auto* clip : juce::Array<te::Clip*> (track.getClips()))
        {
            const bool isWanted = request.clips.empty() || std::ranges::find (request.clips, Project::numberOf (clip->state)) != request.clips.end();
            if (! isWanted || clip->getPosition().getStart() >= end) clip->removeFromParent();
            else
            {
                if (! request.clips.empty()) clip->setMuted (false);
                if (clip->getPosition().getEnd() > end) clip->setEnd (end, true);
            }
        }
    }

    // A solo elsewhere would silence them.
    for (auto* track : te::getAllTracks (copy.edit())) track->setSolo (false);
}

/** The name of the first clip on the tracks that can't be heard because its file is gone. */
std::optional<juce::String> missingFile (const std::vector<te::Track*>& targets)
{
    for (auto* target : targets)
        for (auto* clip : dynamic_cast<te::AudioTrack&> (*target).getClips())
            if (const auto* wave = dynamic_cast<te::WaveAudioClip*> (clip); wave != nullptr && ! wave->isMuted() && audioclips::isMissing (*wave)) return clip->getName();
    return {};
}

/** Takes the clips away from tracks that have no part in what is rendered, so that nothing is prepared for them. */
void keepTracks (te::Edit& edit, const StemTracks& stems)
{
    for (auto* track : te::getAudioTracks (edit))
        if (! stems.heard().contains (track->itemID) && ! stems.muted().contains (track->itemID))
            for (auto* clip : juce::Array<te::Clip*> (track->getClips())) clip->removeFromParent();
}

/** The engine would wait for a file that is gone at every block. */
void leaveOutMissingFiles (te::Edit& edit)
{
    for (auto* track : te::getAudioTracks (edit))
        for (auto* clip : juce::Array<te::Clip*> (track->getClips()))
            if (const auto* wave = dynamic_cast<te::WaveAudioClip*> (clip); wave != nullptr && audioclips::isMissing (*wave)) clip->removeFromParent();
}

/** Shortens a file to what can be heard, but to no less than `least` seconds. */
Result<double> cutSilence (const juce::File& file, double least)
{
    constexpr float silence = 0.00003f;                 // -90 dB
    auto source = audio::FileRecording::open (file);
    if (! source) return source.error();
    juce::AudioBuffer<float> block ((*source)->channels(), 8192);
    std::int64_t end = std::min ((*source)->frames(), (std::int64_t) std::ceil (least * (*source)->sampleRate()));

    for (auto at = (*source)->frames(); at > end;)
    {
        const auto from = std::max (end, at - block.getNumSamples());
        const auto n = (int) (at - from);
        (*source)->read (from, n, block.getArrayOfWritePointers());
        if (block.getMagnitude (0, n) > silence) { end = at; break; }
        at = from;
    }

    if (end == (*source)->frames()) return (double) end / (*source)->sampleRate();
    auto shorter = audio::NewFile::create (file, (*source)->channels(), (*source)->sampleRate());
    if (! shorter) return shorter.error();

    for (std::int64_t at = 0; at < end; at += block.getNumSamples())
    {
        const auto n = (int) std::min<std::int64_t> (block.getNumSamples(), end - at);
        (*source)->read (at, n, block.getArrayOfWritePointers());
        if (! (*shorter)->add (block.getArrayOfReadPointers(), n)) break;
    }

    const double seconds = (double) end / (*source)->sampleRate();
    source->reset();                                    // some systems don't replace a file that is open
    if (auto status = (*shorter)->finish(); ! status) return status.error();
    return seconds;
}
}

Result<std::unique_ptr<TrackRenderJob>> TrackRenderJob::create (const Project& project, const TrackRenderRequest& request)
{
    if (request.to <= request.from) return Error { "there is nothing to render" };
    const auto state = projectfile::capture (project).state;
    ReversedFiles reversed (state);
    te::Edit::Options loading { project.edit().engine, state, te::ProjectItemID::createNewID (te::ProjectID {}) };
    loading.role = te::Edit::forRendering;
    loading.numAudioTracks = 0;
    loading.editFileRetriever = project.edit().editFileRetriever;
    auto edit = te::Edit::createEdit (loading);
    if (edit == nullptr) return Error { "the project could not be copied for rendering" };

    std::unique_ptr<TrackRenderJob> render (new TrackRenderJob (std::make_unique<Project> (std::move (edit)), request, std::move (reversed)));
    if (render->targets.empty()) return Error { "there is no track to render" };
    return render;
}

TrackRenderJob::TrackRenderJob (std::unique_ptr<Project> p, const TrackRenderRequest& r, ReversedFiles files)
    : request (r), reversed (std::move (files)), copy (std::move (p)), targets (audioTracksIn (*copy, r.tracks))
{
    keepClips (*copy, targets, request, timeOf (request.to));
    listenAt (*copy, targets, request.tap);
    stems = std::make_unique<StemTracks> (targets);
    keepTracks (copy->edit(), *stems);
    renderStatus = std::make_unique<te::Edit::ScopedRenderStatus> (copy->edit(), false);
    for (auto* track : te::getAllTracks (copy->edit()))
        if (stems->heard().contains (track->itemID) || stems->muted().contains (track->itemID)) numbers.push_back (Project::numberOf (track->state));
}

TrackRenderJob::~TrackRenderJob() = default;

te::TimePosition TrackRenderJob::timeOf (notation::Ticks t) const      { return copy->edit().tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (t))); }

Result<RenderedTrack> TrackRenderJob::run (const juce::File& destination, const std::atomic<bool>& isCanceled, std::atomic<float>& progress)
{
    auto& edit = copy->edit();
    const Error canceled { "canceled" };
    juce::String problem;
    if (auto status = reversed.write (edit.engine, isCanceled); ! status) return status.error();

    // The engine's own waits for the message thread end the same way when this thread has to exit.
    if (! te::callBlockingCatching ([&]
    {
        if (const auto missing = missingFile (targets)) problem = "the file of '" + *missing + "' is missing";
        leaveOutMissingFiles (edit);
    })) return canceled;
    if (problem.isNotEmpty()) return Error { problem.toStdString() };

    devices::waitForSamples (edit);
    prepareStretchedClips (edit, isCanceled);
    if (isCanceled) return canceled;
    if (destination.getParentDirectory().createDirectory().failed()) return Error { destination.getParentDirectory().getFullPathName().toStdString() + " can't be written to" };

    // The engine stops at the first silence, which can lie between two echoes, so the rest is cut off here.
    const auto start = timeOf (request.from), end = timeOf (request.to);
    te::RenderSpecification spec;
    spec.format = te::RenderFormat::wav;
    spec.sampleRate = request.sampleRate;
    spec.bitDepth = 32;
    spec.channelLayout = "stereo";
    spec.useMasterPlugins = false;
    spec.includeTails = false;
    spec.time = te::TimeRange { start, request.ringsOut ? end + te::TimeDuration::fromSeconds (te::renderTailAllowanceSeconds) : end };
    spec.tracks = stems->heard();
    spec.mutedTracks = stems->muted();
    spec.destination = destination;

    std::unique_ptr<te::ScopedTrackMuter> muter;
    std::unique_ptr<te::Renderer::RenderTask> task;
    const bool isPrepared = te::callBlockingCatching ([&]
    {
        problem = te::validateRenderSpecification (edit, spec).getErrorMessage();
        auto job = problem.isEmpty() ? te::createRenderJob (edit, spec) : std::nullopt;
        if (! job) return;
        job->params.checkNodesForAudio = false;
        muter = std::make_unique<te::ScopedTrackMuter> (edit, job->tracksToMute);
        task = std::make_unique<te::Renderer::RenderTask> ("Render", job->params, &progress, nullptr);
        task->setCancellationCheck ([&] { return isCanceled.load(); });
    });

    if (task != nullptr)
    {
        while (! isCanceled && task->runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}
        problem = task->errorMessage;
    }
    else if (problem.isEmpty()) problem = "the render could not be prepared";

    const float peak = task != nullptr ? task->params.resultMagnitude : 0.0f;
    const bool isTidied = te::callBlockingCatching ([&] { task.reset(); muter.reset(); });
    if (isCanceled || ! isPrepared || ! isTidied) return canceled;
    if (problem.isNotEmpty()) return Error { problem.toStdString() };

    const auto seconds = cutSilence (destination, (end - start).inSeconds());
    if (! seconds) return seconds.error();
    return RenderedTrack { *seconds, peak };
}

Result<RenderedTrack> renderTracks (const Project& project, const TrackRenderRequest& request, const juce::File& destination)
{
    const auto render = TrackRenderJob::create (project, request);
    if (! render) return render.error();
    const std::atomic<bool> isCanceled { false };
    std::atomic<float> progress { 0 };
    return (*render)->run (destination, isCanceled, progress);
}
}
