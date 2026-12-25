#pragma once

#include <array>
#include <juce_audio_formats/juce_audio_formats.h>

namespace daw
{
/** Writes MP3 files at a constant bit rate, with LAME. JUCE reads them, but writes them only through a separate program. */
class Mp3Format final : public juce::AudioFormat
{
public:
    /** In kilobits per second. An index into these is the quality option of a writer. */
    static constexpr std::array bitRates { 128, 192, 256, 320 };

    Mp3Format() : AudioFormat ("MP3", ".mp3") {}

    juce::Array<int> getPossibleSampleRates() override      { return { 32000, 44100, 48000 }; }
    juce::Array<int> getPossibleBitDepths() override        { return { 32 }; }      // what goes in; the file has none
    bool canDoStereo() override                             { return true; }
    bool canDoMono() override                               { return false; }
    bool isCompressed() override                            { return true; }
    juce::StringArray getQualityOptions() override;

    /** Reading is left to JUCE's own format. */
    juce::AudioFormatReader* createReaderFor (juce::InputStream* stream, bool shouldDelete) override
    {
        if (shouldDelete) delete stream;
        return nullptr;
    }

    std::unique_ptr<juce::AudioFormatWriter> createWriterFor (std::unique_ptr<juce::OutputStream>&, const juce::AudioFormatWriterOptions&) override;
};
}
