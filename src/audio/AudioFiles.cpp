#include "AudioFiles.h"
#include <cmath>

namespace daw::audio
{
Result<std::unique_ptr<FileRecording>> FileRecording::open (const juce::File& file, bool isReversed)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    const auto name = "'" + file.getFileName().toStdString() + "'";
    if (reader == nullptr || reader->sampleRate <= 0 || reader->lengthInSamples <= 0) return Error { name + " is missing or can't be read as audio" };
    if ((int) reader->numChannels > maxChannels) return Error { name + " has more than two channels" };
    return std::unique_ptr<FileRecording> (new FileRecording (std::move (reader), isReversed));
}

FileRecording::FileRecording (std::unique_ptr<juce::AudioFormatReader> r, bool reverse)
    : Recording ((int) r->numChannels, r->lengthInSamples, r->sampleRate), reader (std::move (r)), isReversed (reverse) {}

void FileRecording::read (std::int64_t start, int count, float* const* destination)
{
    juce::AudioBuffer<float> view (const_cast<float**> (destination), channels(), count);
    reader->read (&view, 0, count, isReversed ? frames() - start - count : start, true, true);
    if (isReversed) view.reverse (0, count);

    // One sample that isn't a number would spread through everything that is made from it.
    for (int c = 0; c < channels(); ++c)
        for (int i = 0; i < count; ++i)
            if (! std::isfinite (destination[c][i])) destination[c][i] = 0.0f;
}

//==============================================================================
Result<std::unique_ptr<NewFile>> NewFile::create (const juce::File& destination, int channels, double sampleRate)
{
    if (destination.getParentDirectory().createDirectory().failed()) return Error { destination.getParentDirectory().getFullPathName().toStdString() + " can't be written to" };
    std::unique_ptr<NewFile> file (new NewFile (destination, channels));
    std::unique_ptr<juce::OutputStream> stream = file->temporary.getFile().createOutputStream();
    if (stream == nullptr) return file->problem();

    file->writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (sampleRate).withNumChannels (channels).withBitsPerSample (32)
                                                                       .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (file->writer == nullptr) return file->problem();
    return file;
}

bool NewFile::add (const float* const* audio, int count)        { return isWritten = isWritten && writer->writeFromFloatArrays (audio, channels, count); }

Status NewFile::finish()
{
    isWritten = isWritten && writer->flush();
    writer.reset();
    return isWritten && temporary.overwriteTargetFileWithTemporary() ? Status (Ok {}) : Status (problem());
}

Error NewFile::problem() const      { return { "'" + temporary.getTargetFile().getFileName().toStdString() + "' could not be written; the disk may be full" }; }
}
