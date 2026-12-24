#pragma once

#include "dsp/synth/Wavetable.h"
#include <string>
#include <string_view>

/** Ways to make a wavetable: from a formula and from an audio file. Not for the audio thread. */
namespace daw::dsp
{
struct TableResult
{
    std::shared_ptr<const Wavetable> table;     // null if it couldn't be made
    std::string error {};
};

/** The gain that makes a frame as loud as a saw, unless its peaks would then stand too tall. */
double usualGain (const Wavetable::Spectrum&);

/** Brings a frame to the loudness of a saw, unless its peaks would then stand too tall. */
void normalise (Wavetable::Spectrum&);

/** "partials: 1/h^(1+x)" gives the level of each harmonic h, "wave: tanh((1+9*x)*sine(p))" the waveform at
    a phase p from 0 to 1. x is the position in the table, 0 to 1. The number of frames, 32 unless
    "wave 16:" says otherwise, is 1 to 256. Every frame becomes about as loud as a saw. Fails for a
    formula that would take longer than about a second. */
TableResult tableFromFormula (std::string_view);

/** Audio as it comes from a file. */
struct TableAudio
{
    std::vector<float> samples;                 // one channel
    double sampleRate = 48000;
    int cycleLength = 0;                        // if the file says that it holds a table, the samples in each frame

    /** Reads a file, or says why it can't. dsp doesn't read files itself. */
    using Reader = TableAudio (*) (const std::string& path, std::string& error);
};

/** A file of single cycles is taken over with all its frames, the loudest of them as loud as a saw: one that
    says so, or one whose length is a number of 2048-sample frames. From any other sound with a clear pitch, cycles are cut out along its length. */
TableResult tableFromAudio (const TableAudio&);

/** The other way: every frame as 2048 samples, one after the other. */
std::vector<float> audioFromTable (const Wavetable&);
inline constexpr int exportedCycle = 2048;
}
