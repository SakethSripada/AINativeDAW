#pragma once

#include "base/Result.h"
#include "dsp/stretch/Recording.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace daw::audio
{
/** An audio file that is read piece by piece, forward or backward. Any thread but the audio thread. */
class FileRecording final : public dsp::Recording
{
public:
    /** Fails if the file can't be read or has more than two channels. */
    static Result<std::unique_ptr<FileRecording>> open (const juce::File&, bool isReversed = false);

    void read (std::int64_t start, int count, float* const* destination) override;

private:
    FileRecording (std::unique_ptr<juce::AudioFormatReader>, bool isReversed);

    const std::unique_ptr<juce::AudioFormatReader> reader;
    const bool isReversed;
};

/** Writes a file with 32 bits piece by piece. It only exists once finish() has succeeded. */
class NewFile
{
public:
    static Result<std::unique_ptr<NewFile>> create (const juce::File& destination, int channels, double sampleRate);

    bool add (const float* const* channels, int count);
    Status finish();

private:
    NewFile (const juce::File& f, int c) : temporary (f), channels (c) {}

    juce::TemporaryFile temporary;
    const int channels;
    std::unique_ptr<juce::AudioFormatWriter> writer;
    bool isWritten = true;

    Error problem() const;
};
}
