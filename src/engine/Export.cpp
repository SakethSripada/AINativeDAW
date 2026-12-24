#include "Export.h"
#include "devices/DevicePlugin.h"
#include "engine/EngineHost.h"
#include "engine/ProjectFile.h"
#include "engine/StemTracks.h"

namespace daw
{
namespace
{
std::optional<te::RenderFormat> formatFor (const juce::File& file)
{
    const auto extension = file.getFileExtension().toLowerCase();
    if (extension == ".wav")                            return te::RenderFormat::wav;
    if (extension == ".aiff" || extension == ".aif")    return te::RenderFormat::aiff;
    if (extension == ".flac")                           return te::RenderFormat::flac;
    return {};
}

juce::AudioFormat& writerFor (te::Engine& engine, te::RenderFormat format)
{
    auto& formats = engine.getAudioFileFormatManager();
    return format == te::RenderFormat::wav ? *formats.getWavFormat() : format == te::RenderFormat::aiff ? *formats.getAiffFormat() : *formats.getFlacFormat();
}

const Error canceled { "canceled" };

/** Or what rings on after a range would have the next section of the song in it. */
void removeClipsAfter (te::Edit& edit, te::TimePosition end)
{
    for (auto* track : te::getAudioTracks (edit))
        for (auto* clip : juce::Array<te::Clip*> (track->getClips()))
        {
            if (clip->getPosition().getStart() >= end)    clip->removeFromParent();
            else if (clip->getPosition().getEnd() > end)  clip->setEnd (end, true);
        }
}
}

Result<std::unique_ptr<Export>> Export::create (const Project& project, const ExportOptions& options)
{
    const auto format = formatFor (options.file);
    if (! format) return Error { "the file name must end in .wav, .aiff or .flac" };

    if (auto& writer = writerFor (project.edit().engine, *format); ! writer.getPossibleBitDepths().contains (options.bitDepth))
        return Error { writer.getFormatName().toStdString() + " can't store " + std::to_string (options.bitDepth) + " bits" };

    if (options.sampleRate < 8000 || options.sampleRate > 192000) return Error { "the sample rate must be from 8000 to 192000 Hz" };
    if (options.range && options.range->second <= options.range->first) return Error { "the range to export is empty" };
    if (! options.range && project.edit().getLength() <= te::TimeDuration()) return Error { "there is nothing in the song to export" };

    if (! options.allowMissingSamples)
    {
        if (const auto missing = projectfile::missingFiles (project); ! missing.empty())
            return Error { missing.front().getFullPathName().toStdString() + " is missing"
                             + (missing.size() > 1 ? ", and " + std::to_string (missing.size() - 1) + " more files" : "") };
        if (const auto missing = projectfile::missingSounds (project); ! missing.empty()) return Error { missing.front() };
    }

    if (options.file.getParentDirectory().createDirectory().failed())
        return Error { "the folder " + options.file.getParentDirectory().getFullPathName().toStdString() + " can't be written to" };

    const auto state = projectfile::capture (project).state;
    ReversedFiles reversed (state);
    te::Edit::Options loading { project.edit().engine, state, te::ProjectItemID::createNewID (te::ProjectID {}) };
    loading.role = te::Edit::forRendering;
    loading.numAudioTracks = 0;
    auto edit = te::Edit::createEdit (loading);
    if (edit == nullptr) return Error { "the project could not be copied for exporting" };
    if (options.range) removeClipsAfter (*edit, edit->tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (options.range->second))));

    return std::unique_ptr<Export> (new Export (std::make_unique<Project> (std::move (edit)), options, std::move (reversed)));
}

Export::Export (std::unique_ptr<Project> p, const ExportOptions& o, ReversedFiles r)
    : Thread ("Export"), options (o), reversed (std::move (r)), copy (std::move (p)), renderStatus (std::make_unique<te::Edit::ScopedRenderStatus> (copy->edit(), false)) {}

Export::~Export()
{
    *isAlive = false;
    cancel();

    // The render sometimes waits for the message thread. Being told to exit ends that wait,
    // so stopping here can't deadlock.
    stopThread (-1);
}

void Export::start (std::function<void (Status)> callback)
{
    jassert (! isThreadRunning());
    onFinished = std::move (callback);
    startThread();
}

void Export::run()
{
    juce::MessageManager::callAsync ([alive = isAlive, callback = onFinished, status = renderNow()] { if (*alive) callback (status); });
}

float Export::progress() const          { return ((float) passesDone + passProgress) / (float) passes; }

//==============================================================================
te::RenderSpecification Export::specification() const
{
    auto& edit = copy->edit();
    te::RenderSpecification spec;
    spec.format = *formatFor (options.file);
    spec.sampleRate = options.sampleRate;
    spec.bitDepth = options.bitDepth;
    spec.dither = options.bitDepth <= 16;
    spec.channelLayout = "stereo";
    spec.includeTails = options.ending == ExportOptions::Ending::ring;
    spec.wrapRemainder = options.ending == ExportOptions::Ending::wrap;
    spec.time = te::TimeRange { te::TimePosition(), edit.getLength() };

    if (options.range)
    {
        const auto toTime = [&] (notation::Ticks t) { return edit.tempoSequence.toTime (te::BeatPosition::fromBeats (notation::toBeats (t))); };
        spec.time = te::TimeRange { toTime (options.range->first), toTime (options.range->second) };
    }

    return spec;
}

/** Tracks that make sound of their own. Groups are heard through the tracks in them. */
std::vector<te::Track*> Export::audibleTracks() const
{
    std::vector<te::Track*> tracks;
    for (auto* track : te::getAudioTracks (copy->edit()))
        if (track->shouldBePlayed()) tracks.push_back (track);
    return tracks;
}

Status Export::renderNow()
{
    if (auto status = reversed.write (copy->edit().engine, isCanceled); ! status) return status;
    devices::waitForSamples (copy->edit());
    prepareStretchedClips (copy->edit(), isCanceled);

    const bool wantsMix = options.files != ExportOptions::Files::tracks, wantsTracks = options.files != ExportOptions::Files::mix;
    auto spec = specification();
    auto range = *spec.time;

    // Files for tracks have to be equally long, or they don't line up in another program. How long
    // the whole song rings is only known once it has been rendered.
    const bool needsMix = wantsMix || options.ending == ExportOptions::Ending::ring;
    passes = (needsMix ? 1 : 0) + (needsMix && options.level == ExportOptions::Level::headroom ? 1 : 0) + (wantsTracks ? (int) audibleTracks().size() : 0);

    if (needsMix)
    {
        const juce::TemporaryFile temporary (options.file);
        if (const auto rendered = renderMix (spec, temporary.getFile()); ! rendered) return rendered.error();

        if (options.ending == ExportOptions::Ending::ring)
        {
            const auto reader = read (temporary.getFile());
            if (reader == nullptr) return Error { temporary.getFile().getFullPathName().toStdString() + " could not be read back" };
            range = { range.getStart(), te::TimeDuration::fromSeconds ((double) reader->lengthInSamples / reader->sampleRate) };
        }

        if (wantsMix)
        {
            if (! temporary.overwriteTargetFileWithTemporary()) return Error { options.file.getFullPathName().toStdString() + " could not be written" };
            written.push_back (options.file);
        }
    }

    return wantsTracks ? renderTracks (range) : Status (Ok {});
}

Status Export::renderMix (te::RenderSpecification mix, const juce::File& destination)
{
    using Level = ExportOptions::Level;
    mix.normalise = options.level == Level::fullPeak;
    mix.normaliseByLUFS = options.level == Level::streaming;
    mix.normaliseToLevelDb = mix.normalise ? ExportOptions::peakDecibels : ExportOptions::streamingLoudness;
    mix.truePeakCeilingDb = ExportOptions::streamingPeak;

    auto peak = render (mix, destination);
    if (! peak) return peak.error();

    if (options.level == Level::headroom)
    {
        if (*peak <= juce::Decibels::decibelsToGain (ExportOptions::headroomPeak))
        {
            ++passesDone;
        }
        else
        {
            mix.normalise = true;
            mix.normaliseToLevelDb = ExportOptions::headroomPeak;
            if (! destination.deleteFile()) return Error { destination.getFullPathName().toStdString() + " could not be written" };
            if (peak = render (mix, destination); ! peak) return peak.error();
        }
    }

    if (const auto reader = read (destination)) length = (double) reader->lengthInSamples / reader->sampleRate;
    if (options.level == Level::asMixed && options.files != ExportOptions::Files::tracks) noteClipping (destination, options.file, *peak);
    return Ok {};
}

std::unique_ptr<juce::AudioFormatReader> Export::read (const juce::File& file) const
{
    return std::unique_ptr<juce::AudioFormatReader> (writerFor (copy->edit().engine, *formatFor (options.file)).createReaderFor (file.createInputStream().release(), true));
}

/** The peak is from before the samples were cut to their size. Where that happened is seen in the file: it stays at the
    end of its range there. */
void Export::noteClipping (const juce::File& rendered, const juce::File& destination, float peak)
{
    const float over = juce::Decibels::gainToDecibels (peak);
    if (options.bitDepth == 32 || over < 0.05f) return;
    const auto reader = read (rendered);
    if (reader == nullptr) return;

    constexpr float highest = 0.9999f;
    const auto apart = (juce::int64) (reader->sampleRate / 100);
    juce::AudioBuffer<float> audio (2, 1 << 14);
    juce::int64 last = -apart - 1;
    int places = 0;

    for (juce::int64 at = 0; at < reader->lengthInSamples; at += audio.getNumSamples())
    {
        const int count = (int) std::min<juce::int64> (audio.getNumSamples(), reader->lengthInSamples - at);
        reader->read (&audio, 0, count, at, true, true);

        for (int i = 0; i < count; ++i)
        {
            if (std::max (std::abs (audio.getSample (0, i)), std::abs (audio.getSample (1, i))) < highest) continue;
            if (at + i - last > apart) ++places;
            last = at + i;
        }
    }

    clippings.push_back ({ destination, over, places });
}

Status Export::renderTracks (te::TimeRange range)
{
    // Never into the files of an earlier export: some of those may belong to tracks that are gone.
    const auto folder = options.file.getSiblingFile (options.file.getFileNameWithoutExtension() + " tracks").getNonexistentSibling();
    if (folder.createDirectory().failed()) return Error { folder.getFullPathName().toStdString() + " could not be created" };

    auto spec = specification();
    spec.time = range;
    spec.includeTails = false;
    spec.useMasterPlugins = false;

    const auto tracks = audibleTracks();
    const auto digits = juce::String (tracks.size()).length();
    int number = 0;

    for (auto* track : tracks)
    {
        const auto name = juce::String (++number).paddedLeft ('0', juce::jmax (2, digits)) + " " + juce::File::createLegalFileName (track->getName());
        const auto file = folder.getChildFile (name + options.file.getFileExtension());
        const auto peak = render (spec, file, track);

        if (! peak)
        {
            folder.deleteRecursively();
            return peak.error();
        }

        constexpr float silence = 0.0001f;      // Tracktion reports no less than this
        if (*peak <= silence)
        {
            file.deleteFile();
            continue;
        }

        written.push_back (file);
        noteClipping (file, file, *peak);
        if (length == 0) if (const auto reader = read (file)) length = (double) reader->lengthInSamples / reader->sampleRate;
    }

    if (folder.getNumberOfChildFiles (juce::File::findFiles) == 0) folder.deleteFile();
    return Ok {};
}

Result<float> Export::render (te::RenderSpecification spec, const juce::File& destination, te::Track* only)
{
    auto& edit = copy->edit();
    spec.destination = destination;
    passProgress = 0;

    std::unique_ptr<StemTracks> stem;
    std::unique_ptr<te::ScopedTrackMuter> muter;
    std::unique_ptr<te::Renderer::RenderTask> task;
    juce::String problem;

    // Tracktion's own waits for the message thread end the same way when this thread has to exit.
    const bool isPrepared = te::callBlockingCatching ([&]
    {
        if (only != nullptr)
        {
            stem = std::make_unique<StemTracks> (std::vector { only });
            spec.tracks = stem->heard();
            spec.mutedTracks = stem->muted();
        }

        problem = te::validateRenderSpecification (edit, spec).getErrorMessage();
        auto job = problem.isEmpty() ? te::createRenderJob (edit, spec) : std::nullopt;
        if (! job) return;
        job->params.checkNodesForAudio = false;

        // An upper limit, since rendering stops at silence. Tracktion would go by what plugins report.
        if (spec.includeTails || spec.wrapRemainder) job->params.endAllowance = te::TimeDuration::fromSeconds (te::renderTailAllowanceSeconds);
        muter = std::make_unique<te::ScopedTrackMuter> (edit, job->tracksToMute);
        task = std::make_unique<te::Renderer::RenderTask> ("Export", job->params, &passProgress, nullptr);
        task->setCancellationCheck ([this] { return isCanceled.load(); });
    });

    if (task != nullptr)
        while (! isCanceled && task->runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}

    if (task != nullptr) problem = task->errorMessage;
    const float peak = task != nullptr ? task->params.resultMagnitude : 0.0f;
    const bool isTidied = te::callBlockingCatching ([&] { task.reset(); muter.reset(); stem.reset(); });

    if (isCanceled || ! isPrepared || ! isTidied) return canceled;
    if (problem.isNotEmpty()) return Error { problem.toStdString() };

    ++passesDone;
    passProgress = 0;
    return peak;
}
}
