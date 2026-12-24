#pragma once

#include "dsp/Processor.h"
#include "library/PresetText.h"

/** Playing a preset without a project, to hear or measure it before it is used. */
namespace daw::commands
{
struct PlayedNote
{
    double start = 0, length = 1;                       // seconds
    float pitch = 60, velocity = 0.8f;
};

struct Phrase
{
    std::vector<PlayedNote> notes;
    double seconds = 4;                                 // with what rings on
};

struct StereoAudio
{
    std::vector<float> left, right;
};

/** What to play to show a sound: a bass line, chords, a melody, hits. It depends on the preset's
    category, and starts on its note if it gives one. */
Phrase phraseFor (const presets::Preset&);

/** Everything in the preset that this version can't use: unknown settings, values out of range,
    macros that move nothing, wrong words. A file can be read and still have these. */
std::vector<std::string> problemsOf (const presets::Preset&);

/** True if there is an instrument in it, also behind note effects. */
bool playsNotes (const presets::Preset&);

/** True if there are only note effects in it. */
bool isForNotes (const presets::Preset&);

/** Names the first recorded sound the preset plays that isn't installed. Empty if everything is there. */
std::string missingSound (const presets::Preset&);

/** The preset's devices, set up and ready. Any one thread. */
class PresetSound
{
public:
    static constexpr double sampleRate = 48000;
    static constexpr int blockSize = 512;

    static Result<PresetSound> create (const presets::Preset&);

    bool isInstrument() const                           { return hasInstrument; }

    /** True for a preset of note effects alone. A plain synth plays what they make of the phrase. */
    bool isForNotes() const                             { return devices.size() > names.size(); }

    /** The notes that note effects make of a phrase, which are those of the phrase if there are none. */
    std::vector<dsp::NoteEvent> notesOf (const Phrase&);
    double tailSeconds() const;

    /** By how much its devices delay the sound, in samples. */
    int latencySamples() const;

    /** Sets one device to a value from a preset's text. The device is given as Preset::deviceNames() has it. */
    Status set (const std::string& device, const std::string& setting, const std::string& value);

    /** From silence, at 120 BPM. The same phrase always gives the same audio. */
    StereoAudio play (const Phrase&, bool withEffects = true);
    StereoAudio process (StereoAudio);

    /** Told about each piece as soon as it is made. Returning false leaves the rest silent. */
    std::function<bool (const StereoAudio&, std::size_t start, std::size_t count)> onBlock;

    /** How much of one core the last playing took. */
    double cost() const                                 { return lastCost; }

private:
    std::vector<std::string> names;
    std::vector<std::unique_ptr<dsp::Processor>> devices;
    std::size_t numNoteEffects = 0;                     // they are first
    bool hasInstrument = false;
    double lastCost = 0;

    void run (StereoAudio&, std::span<const dsp::NoteEvent>, std::size_t numDevices);
};
}
