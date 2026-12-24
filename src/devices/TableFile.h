#pragma once

#include "base/Result.h"
#include "dsp/sample/SampleBuffer.h"
#include "dsp/synth/TableSource.h"
#include <juce_core/juce_core.h>

/** Wavetables as audio files, which other synths can read as well: single cycles of 2048 samples, one after
    the other, with a note in the file that says so. */
namespace daw::devices
{
/** For dsp::WavetableDevice. Any thread but the audio thread. */
dsp::TableAudio readTableFile (const std::string& path, std::string& error);

/** The same for a sound that is played as it is or in grains. */
std::shared_ptr<const dsp::SampleBuffer> readSoundFile (const std::string& path, std::string& error);

/** Replaces the file. */
Status writeTableFile (const dsp::Wavetable&, const juce::File&);
}
