#include "ImpulseFile.h"
#include <juce_audio_formats/juce_audio_formats.h>

namespace daw::devices
{
dsp::ImpulseAudio readImpulseFile (const std::string& path, std::string& error)
{
    constexpr double longestSeconds = 60, usedSeconds = 20;         // at half size, that much is heard
    const juce::File file (juce::String::fromUTF8 (path.c_str()));
    const auto name = "'" + file.getFileName().toStdString() + "'";
    const auto refuse = [&] (const std::string& reason) { error = reason; return dsp::ImpulseAudio(); };
    if (! file.existsAsFile()) return refuse ("there is no file " + path);

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr)                                                          return refuse (name + " is not an audio file that can be read");
    if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0)                    return refuse (name + " has no audio in it");
    if ((double) reader->lengthInSamples > reader->sampleRate * longestSeconds)     return refuse (name + " is longer than a minute, so it isn't the response of a space");
    if (reader->numChannels > 4)                                                    return refuse (name + " has more than four channels");

    juce::AudioBuffer<float> audio ((int) reader->numChannels, (int) std::min ((double) reader->lengthInSamples, reader->sampleRate * usedSeconds));
    if (! reader->read (audio.getArrayOfWritePointers(), audio.getNumChannels(), 0, audio.getNumSamples())) return refuse (name + " could not be read to the end");

    dsp::ImpulseAudio result;
    result.sampleRate = reader->sampleRate;
    for (int c = 0; c < audio.getNumChannels(); ++c) result.channels.emplace_back (audio.getReadPointer (c), audio.getReadPointer (c) + audio.getNumSamples());
    return result;
}
}
