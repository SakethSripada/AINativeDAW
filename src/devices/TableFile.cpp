#include "TableFile.h"
#include "devices/SampleLoader.h"

namespace daw::devices
{
namespace
{
constexpr const char* cycleChunk = "clm ";              // the usual place for the length of a cycle, as "<!>2048 "

/** The number of samples in a cycle, if the file says so, or 0. */
int cycleLengthIn (const juce::File& file)
{
    juce::FileInputStream in (file);
    char name[5] {};
    const auto readName = [&] { return in.read (name, 4) == 4; };
    if (! in.openedOk() || ! readName() || std::string_view (name) != "RIFF") return 0;
    in.skipNextBytes (4);
    if (! readName() || std::string_view (name) != "WAVE") return 0;

    while (readName())
    {
        const auto size = (juce::uint32) in.readInt();
        const auto next = in.getPosition() + (juce::int64) size + (size & 1);

        if (std::string_view (name) == cycleChunk)
        {
            juce::MemoryBlock text;
            in.readIntoMemoryBlock (text, juce::jmin (64, (int) size));
            const auto written = text.toString();
            return written.startsWith ("<!>") ? juce::jlimit (0, 65536, written.substring (3).getIntValue()) : 0;
        }

        if (! in.setPosition (next) || next >= in.getTotalLength()) return 0;
    }

    return 0;
}
}

dsp::TableAudio readTableFile (const std::string& path, std::string& error)
{
    constexpr double mostSeconds = 60;
    const juce::File file (juce::String::fromUTF8 (path.c_str()));
    const auto sample = readSampleFile (file);

    if (! sample)
    {
        error = sample.error().message;
        return {};
    }

    const auto& buffer = **sample;
    const auto* audio = buffer.channel (0);
    return { { audio, audio + std::min (buffer.numFrames(), (std::int64_t) (mostSeconds * buffer.sampleRate())) }, buffer.sampleRate(), cycleLengthIn (file) };
}

std::shared_ptr<const dsp::SampleBuffer> readSoundFile (const std::string& path, std::string& error)
{
    auto sample = readSampleFile (juce::File (juce::String::fromUTF8 (path.c_str())));
    if (sample) return *sample;
    error = sample.error().message;
    return nullptr;
}

Status writeTableFile (const dsp::Wavetable& table, const juce::File& file)
{
    const auto audio = dsp::audioFromTable (table);
    const float* channels[] { audio.data() };
    const juce::TemporaryFile temporary (file);
    const Error failed { "'" + file.getFileName().toStdString() + "' could not be written" };

    {
        std::unique_ptr<juce::OutputStream> stream = temporary.getFile().createOutputStream();
        if (stream == nullptr) return failed;
        const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (1).withBitsPerSample (32)
                                                                                .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        if (writer == nullptr || ! writer->writeFromFloatArrays (channels, 1, (int) audio.size())) return failed;
    }

    // The note about the cycles goes behind the audio, and the length of the whole into the file's head.
    {
        juce::FileOutputStream out (temporary.getFile());
        if (! out.openedOk()) return failed;
        const auto note = "<!>" + juce::String (dsp::exportedCycle).paddedLeft ('0', 4) + " 00000000 wavetable ";
        out.write (cycleChunk, 4);
        out.writeInt (note.length() + (note.length() & 1));
        out.write (note.toRawUTF8(), (size_t) note.length());
        if (note.length() & 1) out.writeByte (0);
        const auto length = out.getPosition();
        if (! out.setPosition (4) || ! out.writeInt ((int) length - 8)) return failed;
    }

    if (! temporary.overwriteTargetFileWithTemporary()) return failed;
    return Ok {};
}
}
