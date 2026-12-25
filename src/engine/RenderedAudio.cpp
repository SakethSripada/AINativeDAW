#include "RenderedAudio.h"
#include "dsp/dynamics/LoudnessMeter.h"
#include "dsp/dynamics/TruePeak.h"
#include <tracktion_engine/tracktion_engine.h>

namespace daw::rendered
{
namespace
{
constexpr int blockSize = 1 << 14;

std::unique_ptr<juce::AudioFormatReader> open (const juce::File& wav)
{
    return std::unique_ptr<juce::AudioFormatReader> (juce::WavAudioFormat().createReaderFor (wav.createInputStream().release(), true));
}

Error unreadable (const juce::File& wav)        { return Error { wav.getFullPathName().toStdString() + " could not be read back" }; }
}

Result<Reading> measure (const juce::File& wav)
{
    const auto reader = open (wav);
    if (reader == nullptr) return unreadable (wav);

    Reading reading;
    reading.seconds = (double) reader->lengthInSamples / reader->sampleRate;
    std::array<dsp::TruePeakDetector, 2> detectors;
    juce::AudioBuffer<float> audio (2, blockSize);
    const auto apart = (juce::int64) (reader->sampleRate / 100);
    juce::int64 last = -apart - 1;

    // Beyond the end is silence, which lets the detectors finish.
    for (juce::int64 at = 0; at < reader->lengthInSamples + dsp::TruePeakDetector::latency; at += blockSize)
    {
        reader->read (&audio, 0, blockSize, at, true, true);

        for (int i = 0; i < blockSize; ++i)
        {
            const float floor = std::min (reading.peak, 1.0f);
            const float now = std::max (detectors[0].next (audio.getSample (0, i), floor), detectors[1].next (audio.getSample (1, i), floor));
            reading.peak = std::max (reading.peak, now);
            if (now <= 1.0f) continue;
            if (at + i - last > apart) ++reading.places;
            last = at + i;
        }
    }

    return reading;
}

float loudnessAt (const juce::File& wav, float gain)
{
    dsp::LoudnessMeter meter;
    const auto reader = open (wav);
    if (reader == nullptr) return dsp::LoudnessMeter::silence;
    meter.prepare (reader->sampleRate);
    juce::AudioBuffer<float> audio (2, blockSize);

    for (juce::int64 at = 0; at < reader->lengthInSamples; at += blockSize)
    {
        const int count = (int) std::min<juce::int64> (blockSize, reader->lengthInSamples - at);
        reader->read (&audio, 0, count, at, true, true);
        audio.applyGain (0, count, gain);
        meter.process (audio.getReadPointer (0), audio.getReadPointer (1), count);
    }

    return meter.integrated();
}

Status write (const juce::File& wav, const juce::File& destination, juce::AudioFormat& format, const juce::AudioFormatWriterOptions& options, float gain)
{
    const int bitDepth = options.getBitsPerSample();
    const auto failed = [&] { return Error { destination.getFullPathName().toStdString() + " could not be written" }; };
    const auto reader = open (wav);
    if (reader == nullptr) return unreadable (wav);

    const juce::TemporaryFile temporary (destination);

    {
        std::unique_ptr<juce::OutputStream> stream = temporary.getFile().createOutputStream();
        if (stream == nullptr) return failed();
        const auto writer = format.createWriterFor (stream, options.withSampleRate (reader->sampleRate).withNumChannels (2));
        if (writer == nullptr) return failed();

        std::array<tracktion::engine::Ditherer, 2> ditherers;
        for (auto& d : ditherers) d.reset (bitDepth);
        juce::AudioBuffer<float> audio (2, blockSize);

        for (juce::int64 at = 0; at < reader->lengthInSamples; at += blockSize)
        {
            const int count = (int) std::min<juce::int64> (blockSize, reader->lengthInSamples - at);
            reader->read (&audio, 0, count, at, true, true);
            audio.applyGain (0, count, gain);
            for (int c = 0; c < 2 && bitDepth <= 16; ++c) ditherers[(std::size_t) c].process (audio.getWritePointer (c), count);
            if (! writer->writeFromAudioSampleBuffer (audio, 0, count)) return failed();
        }
    }

    if (! temporary.overwriteTargetFileWithTemporary()) return failed();
    return Ok {};
}
}
