#include "Export.h"
#include "devices/DevicePlugin.h"
#include "engine/ProjectFile.h"

namespace daw
{
namespace
{
juce::AudioFormat* formatFor (te::Engine& engine, const juce::File& file)
{
    auto& formats = engine.getAudioFileFormatManager();
    const auto extension = file.getFileExtension().toLowerCase();
    if (extension == ".wav")                            return formats.getWavFormat();
    if (extension == ".aiff" || extension == ".aif")    return formats.getAiffFormat();
    if (extension == ".flac")                           return formats.getFlacFormat();
    return nullptr;
}
}

Result<std::unique_ptr<Export>> Export::create (const Project& project, const ExportOptions& options)
{
    auto* format = formatFor (project.edit().engine, options.file);
    if (format == nullptr) return Error { "the file name must end in .wav, .aiff or .flac" };

    if (! format->getPossibleBitDepths().contains (options.bitDepth))
        return Error { format->getFormatName().toStdString() + " can't store " + std::to_string (options.bitDepth) + " bits" };

    if (options.sampleRate < 8000 || options.sampleRate > 192000) return Error { "the sample rate must be from 8000 to 192000 Hz" };
    if (options.range && options.range->second <= options.range->first) return Error { "the range to export is empty" };
    if (! options.range && project.edit().getLength() <= te::TimeDuration()) return Error { "there is nothing in the song to export" };

    if (! options.allowMissingSamples)
        if (const auto missing = projectfile::missingFiles (project); ! missing.empty())
            return Error { missing.front().getFullPathName().toStdString() + " is missing"
                             + (missing.size() > 1 ? ", and " + std::to_string (missing.size() - 1) + " more files" : "") };

    if (options.file.getParentDirectory().createDirectory().failed())
        return Error { "the folder " + options.file.getParentDirectory().getFullPathName().toStdString() + " can't be written to" };

    project.edit().flushState();
    auto state = project.edit().state.createCopy();
    std::vector<Reversed> reversed;
    useReversedFiles (state, reversed);
    te::Edit::Options loading { project.edit().engine, state, te::ProjectItemID::createNewID (te::ProjectID {}) };
    loading.role = te::Edit::forRendering;
    loading.numAudioTracks = 0;
    auto edit = te::Edit::createEdit (loading);
    if (edit == nullptr) return Error { "the project could not be copied for exporting" };

    return std::unique_ptr<Export> (new Export (std::make_unique<Project> (std::move (edit)), options, std::move (reversed)));
}

Export::Export (std::unique_ptr<Project> p, const ExportOptions& o, std::vector<Reversed> r)
    : Thread ("Export"), options (o), copy (std::move (p)), reversed (std::move (r))
{
    auto& edit = copy->edit();
    renderStatus = std::make_unique<te::Edit::ScopedRenderStatus> (edit, false);
    temporary = std::make_unique<juce::TemporaryFile> (options.file);
}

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

/** The engine turns files around only in projects that play, which this copy isn't. So here the
    clips get files of their own, written before rendering. */
void Export::useReversedFiles (juce::ValueTree tree, std::vector<Reversed>& files)
{
    if (tree.hasType (te::IDs::AUDIOCLIP) && tree[te::IDs::isReversed])
    {
        const juce::File source (tree[te::IDs::source].toString());
        auto file = std::find_if (files.begin(), files.end(), [&] (auto& f) { return f.source == source; });
        if (file == files.end()) file = files.insert (files.end(), { source, std::make_unique<juce::TemporaryFile> (".wav") });

        tree.setProperty (te::IDs::source, file->result->getFile().getFullPathName(), nullptr);
        tree.removeProperty (te::IDs::isReversed, nullptr);
    }

    for (auto child : tree) useReversedFiles (child, files);
}

Status Export::writeReversedFiles()
{
    auto& engine = copy->edit().engine;

    for (auto& file : reversed)
    {
        if (isCancelled) break;
        if (! file.source.existsAsFile()) continue;         // silent, like any missing file

        std::atomic<float> progress { 0 };
        if (! te::AudioFileUtils::reverse (engine, file.source, file.result->getFile(), progress))
            return Error { "'" + file.source.getFileName().toStdString() + "' could not be reversed; the disk may be full" };

        engine.getAudioFileManager().checkFileForChanges (te::AudioFile (engine, file.result->getFile()));
    }

    return Ok {};
}

/** The task reads what each clip plays as soon as it is made, so the files have to be there. */
void Export::makeTask()
{
    auto& edit = copy->edit();
    te::Renderer::Parameters parameters (edit);
    parameters.destFile = temporary->getFile();
    parameters.audioFormat = formatFor (edit.engine, options.file);
    parameters.bitDepth = options.bitDepth;
    parameters.ditheringEnabled = options.bitDepth <= 16;
    parameters.sampleRateForAudio = options.sampleRate;
    parameters.useMasterPlugins = true;
    parameters.canRenderInMono = false;
    parameters.checkNodesForAudio = false;
    parameters.endAllowance = te::TimeDuration::fromSeconds (options.longestTailSeconds);
    parameters.tracksToDo = te::toBitSet (te::getAllTracks (edit));
    parameters.time = { te::TimePosition(), edit.getLength() };

    if (options.range)
    {
        const auto toTime = [&] (notation::Ticks t) { return edit.tempoSequence.toTime (te::BeatPosition::fromBeats ((double) t / (double) notation::ticksPerBeat)); };
        parameters.time = { toTime (options.range->first), toTime (options.range->second) };
    }

    task = std::make_unique<te::Renderer::RenderTask> ("Export", parameters, &progressValue, nullptr);
    task->setCancellationCheck ([this] { return isCancelled.load(); });
}

Status Export::renderNow()
{
    if (auto status = writeReversedFiles(); ! status) return status;

    // Making it waits for the message thread, and throws if the export is deleted meanwhile.
    try                                 { makeTask(); }
    catch (const std::runtime_error&)   { return Error { "cancelled" }; }

    devices::waitForSamples (copy->edit());

    while (! isCancelled && task->runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain) {}

    if (isCancelled)                        return Error { "cancelled" };
    if (task->errorMessage.isNotEmpty())    return Error { task->errorMessage.toStdString() };
    if (! temporary->overwriteTargetFileWithTemporary()) return Error { options.file.getFullPathName().toStdString() + " could not be written" };
    return Ok {};
}
}
