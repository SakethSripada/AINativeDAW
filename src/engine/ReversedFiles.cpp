#include "ReversedFiles.h"

namespace daw
{
void ReversedFiles::redirect (juce::ValueTree tree)
{
    if (tree.hasType (te::IDs::AUDIOCLIP) && tree[te::IDs::isReversed])
    {
        const juce::File source (tree[te::IDs::source].toString());
        auto file = std::find_if (files.begin(), files.end(), [&] (auto& f) { return f.source == source; });
        if (file == files.end()) file = files.insert (files.end(), { source, std::make_unique<juce::TemporaryFile> (".wav") });

        tree.setProperty (te::IDs::source, file->result->getFile().getFullPathName(), nullptr);
        tree.removeProperty (te::IDs::isReversed, nullptr);
        tree.setProperty (ids::playsReversedFile, true, nullptr);       // its markers count from the other end
    }

    for (auto child : tree) redirect (child);
}

Status ReversedFiles::write (te::Engine& engine, const std::atomic<bool>& isCancelled)
{
    for (auto& file : files)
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
}
