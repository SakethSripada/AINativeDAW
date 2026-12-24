#pragma once

#include "commands/PresetSound.h"
#include "dsp/analysis/SoundProfile.h"

/** What a preset has to pass before it comes with the application. Nobody can listen to hundreds
    of sounds after every change, so this finds what is measurably wrong. It can't say that a sound
    is good. */
namespace daw::test
{
struct Failure
{
    std::string preset, gate, reason;                   // the preset as "wavetable/Glass Bell"
};

struct GateReport
{
    presets::Preset preset;
    dsp::SoundProfile profile;                          // of its phrase, or of what an effect makes of its test sound
    std::vector<Failure> failures;
    double cost = 0;                                    // share of one core; only right if nothing else runs in the program
    float correction = 0;                               // dB that would bring it to the level it should have
    float centerBefore = 0;                             // Hz, of the sound an effect was given
    float dcBefore = -200;                              // dBFS, likewise
    float ownDistance = 0;                              // between two notes of it
    std::shared_ptr<const dsp::SoundSpectra> spectra;   // for comparing it with others of its kind
    std::vector<dsp::NoteEvent> notes;                  // what note effects make of the phrase
    std::vector<float> melody;                          // of an effect for voices: the pitch every few ms, or -1
    commands::StereoAudio audio;                        // only if asked for
};

std::string pathOf (const presets::Preset&);

/** Everything that can be said about a preset by itself. */
GateReport checkPreset (const presets::Preset&, bool shouldKeepAudio = false);

/** Compares presets with each other: those of one kind have to differ, and words such as "bright" have to be true. */
void compareAll (std::vector<GateReport>&);

/** Both of the above, on several threads. */
std::vector<GateReport> checkAll (const std::vector<presets::Preset>&, int numThreads, bool shouldKeepAudio = false);
}
