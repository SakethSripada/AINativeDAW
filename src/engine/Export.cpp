#include "Export.h"
#include "audio/Mp3Format.h"
#include "devices/DevicePlugin.h"
#include "dsp/dynamics/LoudnessMeter.h"
#include "engine/EngineHost.h"
#include "engine/ProjectFile.h"
#include "engine/StemTracks.h"

namespace daw
{
namespace
{
/** Nothing for a kind of file that can't be written. */
juce::AudioFormat* formatFor (te::Engine& engine, const juce::File& file)
{
    static Mp3Format mp3;
    auto& formats = engine.getAudioFileFormatManager();
    const auto extension = file.getFileExtension().toLowerCase();
    if (extension == ".wav")                            return formats.getWavFormat();
    if (extension == ".aiff" || extension == ".aif")    return formats.getAiffFormat();
    if (extension == ".flac")                           return formats.getFlacFormat();
    if (extension == ".mp3")                            return &mp3;
    return nullptr;
}

/** What to write files with. The index of a bit rate MP3 doesn't have is one after the last. */
juce::AudioFormatWriterOptions writingOptions (const ExportOptions& options)
{
    if (! options.isMp3()) return juce::AudioFormatWriterOptions().withBitsPerSample (options.bitDepth);
    const auto& rates = Mp3Format::bitRates;
    return juce::AudioFormatWriterOptions().withBitsPerSample (32).withQualityOptionIndex ((int) (std::ranges::find (rates, options.bitRate) - rates.begin()));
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
    auto* format = formatFor (project.edit().engine, options.file);
    if (format == nullptr) return Error { "the file name must end in .wav, .aiff, .flac or .mp3" };

    if (options.isMp3())
    {
        const auto names = [] (const auto& numbers) { juce::StringArray all; for (int n : numbers) all.add (juce::String (n)); return all.joinIntoString (", ").toStdString(); };
        if (const auto rates = format->getPossibleSampleRates(); ! rates.contains (juce::roundToInt (options.sampleRate))) return Error { "an MP3 file has a sample rate of " + names (rates) + " Hz" };
        if (std::ranges::find (Mp3Format::bitRates, options.bitRate) == Mp3Format::bitRates.end()) return Error { "the bit rate must be one of " + names (Mp3Format::bitRates) };
    }
    else if (! format->getPossibleBitDepths().contains (options.bitDepth))
        return Error { format->getFormatName().toStdString() + " can't store " + std::to_string (options.bitDepth) + " bits" };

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
    spec.format = te::RenderFormat::wav;
    spec.sampleRate = options.sampleRate;
    spec.bitDepth = 32;
    spec.dither = false;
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
    passes = (needsMix ? 1 : 0) + (wantsTracks ? (int) audibleTracks().size() : 0);

    if (needsMix)
    {
        if (auto status = renderFile (spec, wantsMix ? options.file : juce::File()); ! status) return status;
        if (options.ending == ExportOptions::Ending::ring) range = { range.getStart(), te::TimeDuration::fromSeconds (length) };
    }

    if (wantsTracks)
        if (auto status = renderTracks (range); ! status) return status;

    return writeWaiting();
}

/** Renders without cutting anything off. The files wait until the last has been measured, for one amount that fits all of
    them, and so that canceling leaves what was there before. Without a destination, only the length is wanted. */
Status Export::renderFile (te::RenderSpecification spec, const juce::File& destination, te::Track* only)
{
    auto audio = std::make_unique<juce::TemporaryFile> (options.file.withFileExtension (".wav"));
    const auto loudest = render (spec, audio->getFile(), only);
    if (! loudest) return loudest.error();

    constexpr float silence = 0.0001f;      // Tracktion reports no less than this
    if (only != nullptr && *loudest <= silence) return Ok {};

    const auto reading = rendered::measure (audio->getFile());
    if (! reading) return reading.error();
    length = reading->seconds;
    if (destination == juce::File()) return Ok {};

    waiting.push_back ({ std::move (audio), destination, *reading });
    return Ok {};
}

/** What to turn all waiting files up or down by: one amount, so that tracks still add up to the mix. No true peak of any
    of them goes above the ceiling for it. Nothing here limits, so a loudness can be out of reach. */
float Export::gainForAll()
{
    using Level = ExportOptions::Level;
    float peak = 0;
    for (auto& w : waiting) peak = std::max (peak, w.reading.peak);
    if (options.level == Level::asMixed || peak < 1.0e-4f) return 1;

    const float atCeiling = juce::Decibels::decibelsToGain (ExportOptions::ceiling) / peak;
    if (options.level == Level::fullPeak) return atCeiling;
    if (options.level == Level::headroom) return std::min (1.0f, atCeiling);

    // Tracks by themselves have no loudness that means anything for the song.
    const auto& mix = waiting.front();
    float gain = std::min (1.0f, atCeiling), now = mix.destination == options.file ? rendered::loudnessAt (mix.audio->getFile(), gain) : dsp::LoudnessMeter::silence;
    isUnmeasured = now <= dsp::LoudnessMeter::silence;
    if (isUnmeasured) return gain;

    for (int i = 0; i < 5 && std::abs (options.loudness - now) > 0.03f && ! isCanceled; ++i)
    {
        const float next = std::min (atCeiling, gain * juce::Decibels::decibelsToGain (options.loudness - now));
        if (std::exchange (gain, next) == next) break;
        now = rendered::loudnessAt (mix.audio->getFile(), gain);
    }

    mixLoudness = now;
    missing = gain == atCeiling ? std::max (0.0f, options.loudness - now) : 0.0f;
    return gain;
}

Status Export::writeWaiting()
{
    if (waiting.empty()) return Ok {};
    const float gain = gainForAll();
    if (! mixLoudness && waiting.front().destination == options.file)
        if (const float loudness = rendered::loudnessAt (waiting.front().audio->getFile(), gain); loudness > dsp::LoudnessMeter::silence) mixLoudness = loudness;

    for (auto& w : waiting)
    {
        if (isCanceled) return canceled;
        if (auto status = rendered::write (w.audio->getFile(), w.destination, *formatFor (copy->edit().engine, options.file), writingOptions (options), gain); ! status) return status;
        w.audio.reset();
        written.push_back (w.destination);

        const float over = juce::Decibels::gainToDecibels (w.reading.peak);
        if (options.level == ExportOptions::Level::asMixed && (options.bitDepth < 32 || options.isMp3()) && over >= 0.05f) clippings.push_back ({ w.destination, over, w.reading.places });
    }

    waiting.clear();
    return Ok {};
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
    auto status = Status (Ok {});

    for (auto* track : tracks)
    {
        const auto name = juce::String (++number).paddedLeft ('0', juce::jmax (2, digits)) + " " + juce::File::createLegalFileName (track->getName());
        if (status = renderFile (spec, folder.getChildFile (name + options.file.getFileExtension()), track); ! status) break;
    }

    if (status) status = writeWaiting();
    if (! status) folder.deleteRecursively();
    else if (folder.getNumberOfChildFiles (juce::File::findFiles) == 0) folder.deleteFile();
    return status;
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
