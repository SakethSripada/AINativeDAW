#pragma once

#include "base/Result.h"
#include <juce_audio_formats/juce_audio_formats.h>

/** Audio that was rendered as floating point, which holds any level, on its way into the file that was asked for. */
namespace daw::rendered
{
struct Reading
{
    float peak = 0;                 // of the waveform between the samples too, as a factor
    int places = 0;                 // stretches of time above 1, with more than a moment between them
    double seconds = 0;
};

Result<Reading> measure (const juce::File& wav);

/** The integrated loudness once it is turned up or down. That isn't always as many decibels more: how much of the
    quiet parts counts depends on the level. */
float loudnessAt (const juce::File& wav, float gain);

/** Turns it up or down and writes it in another format, with dither at 16 bits. Takes the place of a file that is there,
    once it is complete. The options say the bit depth and the quality; the rest is that of the audio. */
Status write (const juce::File& wav, const juce::File& destination, juce::AudioFormat&, const juce::AudioFormatWriterOptions&, float gain);
}
