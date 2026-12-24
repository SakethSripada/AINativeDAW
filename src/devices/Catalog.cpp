#include "Catalog.h"
#include "base/OldNames.h"
#include "devices/ImpulseFile.h"
#include "devices/TableFile.h"
#include "dsp/devices/amp/AmpDevice.h"
#include "dsp/devices/arp/ArpDevice.h"
#include "dsp/devices/bass808/Bass808.h"
#include "dsp/devices/character/CharacterDevice.h"
#include "dsp/devices/chord/ChordDevice.h"
#include "dsp/devices/clipper/ClipperDevice.h"
#include "dsp/devices/compressor/CompressorDevice.h"
#include "dsp/devices/convolution/ConvolutionDevice.h"
#include "dsp/devices/crush/CrushDevice.h"
#include "dsp/devices/deesser/DeesserDevice.h"
#include "dsp/devices/delay/DelayDevice.h"
#include "dsp/devices/drum/DrumDevice.h"
#include "dsp/devices/epiano/EpianoDevice.h"
#include "dsp/devices/eq/EqDevice.h"
#include "dsp/devices/filter/FilterDevice.h"
#include "dsp/devices/fm/FmDevice.h"
#include "dsp/devices/gate/GateDevice.h"
#include "dsp/devices/harmony/HarmonyDevice.h"
#include "dsp/devices/graindelay/GrainDelayDevice.h"
#include "dsp/devices/humanize/HumanizeDevice.h"
#include "dsp/devices/kit/KitDevice.h"
#include "dsp/devices/limiter/LimiterDevice.h"
#include "dsp/devices/mallet/MalletDevice.h"
#include "dsp/devices/modulation/ModulationDevice.h"
#include "dsp/devices/multiband/MultibandDevice.h"
#include "dsp/devices/noteecho/NoteEchoDevice.h"
#include "dsp/devices/organ/OrganDevice.h"
#include "dsp/devices/resonance/ResonanceDevice.h"
#include "dsp/devices/reverb/ReverbDevice.h"
#include "dsp/devices/rotary/RotaryDevice.h"
#include "dsp/devices/sampler/Sampler.h"
#include "dsp/devices/saturator/SaturatorDevice.h"
#include "dsp/devices/scale/ScaleDevice.h"
#include "dsp/devices/shifter/ShifterDevice.h"
#include "dsp/devices/slicer/Slicer.h"
#include "dsp/devices/tape/TapeDevice.h"
#include "dsp/devices/steps/StepsDevice.h"
#include "dsp/devices/timegate/TimeGateDevice.h"
#include "dsp/devices/transient/TransientDevice.h"
#include "dsp/devices/tune/TuneDevice.h"
#include "dsp/devices/utility/UtilityDevice.h"
#include "dsp/devices/vocoder/VocoderDevice.h"
#include "dsp/devices/wavetable/WavetableDevice.h"
#include "sampled/InstrumentDevice.h"

namespace daw::devices
{
namespace
{
template <class Device>
std::unique_ptr<dsp::Processor> make()
{
    if constexpr (requires { Device::create(); }) return Device::create();
    else                                          return std::make_unique<Device>();
}

SampleLoader::Install prepareForSampler (SamplePtr sample)
{
    auto map = sample != nullptr ? dsp::SampleMap::single (sample) : nullptr;
    return [map] (dsp::Processor& device) { static_cast<dsp::SamplerDevice&> (device).setSamples (map); };
}

SampleLoader::Install prepareForSlicer (SamplePtr sample)
{
    std::shared_ptr<const dsp::SliceSource> source;
    if (sample != nullptr) source = dsp::SliceSource::analyze (sample);
    return [source] (dsp::Processor& device) { static_cast<dsp::SlicerDevice&> (device).setSource (source); };
}

std::unique_ptr<dsp::Processor> makeSynth()     { return std::make_unique<dsp::WavetableDevice> (readTableFile, readSoundFile); }
std::unique_ptr<dsp::Processor> makeConvolution()       { return std::make_unique<dsp::ConvolutionDevice> (readImpulseFile); }
std::unique_ptr<dsp::Processor> makeAmp()               { return std::make_unique<dsp::AmpDevice> (readImpulseFile); }

/** In the order that lists show them, with the types of a category together. */
std::vector<DeviceType>& types()
{
    static std::vector<DeviceType> list
    {
        { "bass808", "808 Bass", "Bass drum synth with slides, punch, drive and long decays", make<dsp::Bass808Device>, "Drums", "bass sub kick trap drill" },
        { "drum", "Drum Synth", "One drum per device: kick, snare, clap, hats, rim, tom, perc or cowbell", make<dsp::DrumDevice>, "Drums", "kick snare clap hat hihat percussion machine" },
        { "kit", "Drum Kit", "A whole kit on one track: 20 drums on the usual keys, each with its own sound", make<dsp::KitDevice>, "Drums", "drums drumkit machine kick snare clap hat tom cymbal percussion beat" },
        { "sampler", "Sampler", "Plays one sample across the keys: one-shots, 808s and loops", make<dsp::SamplerDevice>, "Sampled", "sample one-shot", prepareForSampler },
        { "slicer", "Slicer", "Cuts a loop into slices and puts each on its own key", make<dsp::SlicerDevice>, "Sampled", "chop loop break", prepareForSlicer },
        { "instrument", "Recorded Instrument", "Plays recorded pianos, guitars, basses, drum kits and orchestras from sound packs", make<sampled::InstrumentDevice>, "Sampled", "recorded multisample piano keys guitar strings brass sfz soundfont" },
        { "wavetable", "Synth", "Three unison wavetable oscillators, a sample, grains, a sub and noise through two filters, with envelopes, LFOs and connections between them", makeSynth, "Synth", "synthesizer lead pad bass pluck keys" },
        { "fm", "FM Synth", "Eight operators that modulate each other in any way, each with its own envelope, for bells, electric pianos, basses and plucks", make<dsp::FmDevice>, "Synth", "frequency phase modulation operator digital bell synthesizer electric piano" },
        { "epiano", "Electric Piano", "Tines or reeds struck by hammers in front of pickups, modeled up to the amplifier and its tremolo", make<dsp::EpianoDevice>, "Keys", "electric piano ep tine reed stage suitcase keys rnb soul modeled" },
        { "organ", "Organ", "Tonewheels mixed by nine drawbars, with percussion, key click, vibrato and drive", make<dsp::OrganDevice>, "Keys", "tonewheel drawbar organ gospel jazz rock church keys modeled" },
        { "mallet", "Mallets and Strings", "Marimba, vibraphone, kalimba, bells, harp, guitars and more, modeled as what vibrates in them", make<dsp::MalletDevice>, "Keys", "marimba vibraphone vibes xylophone glockenspiel kalimba music box tubular church bell steel drum pan harp guitar koto pizzicato pluck modeled physical" },
        { "arp", "Arpeggiator", "Plays the notes of held chords one after the other, in time with the song", make<dsp::ArpDevice>, "Notes", "arpeggio pattern sequence note effect midi" },
        { "chord", "Chord", "Turns single notes into chords, also those of the song's key, and strums them", make<dsp::ChordDevice>, "Notes", "chords harmony strum note effect midi" },
        { "scale", "Scale", "Keeps notes in a key and moves them by its steps", make<dsp::ScaleDevice>, "Notes", "key quantize transpose pitch note effect midi" },
        DeviceType { "humanize", "Humanize", "Makes timing, velocity and length of notes a little uneven, as if played by hand", make<dsp::HumanizeDevice>, "Notes", "humanize random feel groove velocity chance note effect midi" }.storedAs ("humanise"),
        { "noteecho", "Note Echo", "Repeats notes in time with the song, softer or at other pitches each time", make<dsp::NoteEchoDevice>, "Notes", "delay repeat ratchet note effect midi" },
        { "eq", "Parametric EQ", "Shapes tone with up to 24 bands, which can also react to level", make<dsp::EqDevice>, "EQ and filter", "equalizer tone low cut high shelf" },
        { "filter", "Filter", "Low-pass, high-pass, comb and vowel filters that can move by themselves", make<dsp::FilterDevice>, "EQ and filter", "lowpass highpass wah vowel sweep" },
        { "compressor", "Compressor", "Evens out level, adds punch or glue, or ducks to a sidechain", make<dsp::CompressorDevice>, "Dynamics", "glue punch sidechain ducking pump" },
        { "character", "Character Compressor", "Four kinds of old circuits: slow light, fast transistors, warm tubes and a clean bus", make<dsp::CharacterDevice>, "Dynamics", "optical opto fet variable mu vari-mu tube vca bus glue vintage analog leveler compressor" },
        { "multiband", "Multiband", "Evens out lows, mids and highs separately, or lifts quiet detail in each", make<dsp::MultibandDevice>, "Dynamics", "multiband compressor upward loud master" },
        { "limiter", "Limiter", "Raises loudness while keeping peaks under a ceiling", make<dsp::LimiterDevice>, "Dynamics", "loudness master maximizer brickwall" },
        { "clipper", "Clipper", "Cuts peaks off at a ceiling, for loud drums, 808s and masters", make<dsp::ClipperDevice>, "Dynamics", "hard clip soft clip loudness drums master" },
        { "gate", "Gate", "Mutes what is quieter than a threshold, expands, or opens to notes", make<dsp::GateDevice>, "Dynamics", "noise gate expander ducker trance" },
        { "transient", "Transient Shaper", "Gives hits more or less attack and ring, however loud they are", make<dsp::TransientDevice>, "Dynamics", "punch attack sustain snap drums designer" },
        { "deesser", "De-esser", "Turns down S sounds and leaves the rest of the voice alone", make<dsp::DeesserDevice>, "Dynamics", "vocal sibilance hiss harsh" },
        { "resonance", "Resonance Suppressor", "Turns down harsh notes, rings and whistles for as long as they stick out", make<dsp::ResonanceDevice>, "Dynamics", "resonance smooth harsh cymbals vocal spectral dynamic eq ring whistle mud" },
        { "tune", "Tune", "Brings a voice in tune with the song's key, gently or as the hard modern effect", make<dsp::TuneDevice>, "Vocal", "vocal pitch correction tuning autotune auto-tune singer rap robot voice" },
        { "harmony", "Harmony", "Adds up to four voices that sing along in the song's key, or the notes you play", make<dsp::HarmonyDevice>, "Vocal", "vocal harmonizer choir backing vocals double thirds octave voice" },
        { "vocoder", "Vocoder", "Makes a synth or another track speak with the voice that comes in", make<dsp::VocoderDevice>, "Vocal", "vocal robot talkbox talk box choir voice synth" },
        { "saturator", "Saturator", "Adds warmth, harmonics or heavy distortion", make<dsp::SaturatorDevice>, "Distortion", "overdrive fuzz tube tape warmth" },
        { "amp", "Amplifier", "Guitar and bass amplifiers from clean to high gain, with speaker cabinets and a microphone", makeAmp, "Distortion", "guitar amp bass cabinet cab speaker tube overdrive distortion crunch metal" },
        { "tape", "Tape", "Tape machines, cassettes and records: warmth, wavering pitch, dropouts, hiss and crackle", make<dsp::TapeDevice>, "Distortion", "saturation wow flutter hiss vinyl crackle noise cassette record lofi lo-fi warmth vintage worn" },
        { "crush", "Crush", "Lowers the bits and the sample rate, from a soft grain to broken toys", make<dsp::CrushDevice>, "Distortion", "bitcrusher bit crusher downsample decimator sample rate reduction lofi 8-bit 12-bit retro" },
        { "modulation", "Modulation", "Chorus, ensemble, flanger, phaser, vibrato, tremolo, rotary speaker and doubler", make<dsp::ModulationDevice>, "Modulation", "chorus ensemble dimension flanger phaser vibrato tremolo harmonic autopan auto-pan pan rotary organ speaker doubler adt widen" },
        { "rotary", "Rotary Speaker", "A cabinet for organs in which a horn and a drum turn, each at its own speed, in front of two microphones", make<dsp::RotaryDevice>, "Modulation", "rotary rotating speaker organ horn drum doppler swirl cabinet amplifier" },
        { "shifter", "Shifter", "Moves all tones by the same number of hertz, or rings them like a bell", make<dsp::ShifterDevice>, "Modulation", "frequency shifter ring modulator ringmod metallic robot barber pole" },
        { "graindelay", "Grain Delay", "Echoes in short grains with a pitch, place and direction of their own, and a freeze that holds a moment", make<dsp::GrainDelayDevice>, "Space", "granular freeze cloud shimmer texture echo glitch" },
        { "delay", "Delay", "Stereo, ping-pong and mid/side echoes in time with the song", make<dsp::DelayDevice>, "Space", "echo dub ping-pong" },
        { "reverb", "Reverb", "Rooms, halls, plates and long ambient spaces", make<dsp::ReverbDevice>, "Space", "room hall plate ambience" },
        { "convolution", "Convolution Reverb", "Real rooms, plates, springs, small speakers and stranger spaces, or an impulse file of your own", makeConvolution, "Space", "impulse response ir room hall plate spring speaker cabinet reverb ambience" },
        { "steps", "Step Effects", "Volume, filter, pan, pitch, repeats and reverse in steps that you draw, in time with the song", make<dsp::StepsDevice>, "Rhythm", "sequencer trance gate stutter glitch repeat pattern slicer" },
        { "timegate", "Time Gate", "Half-time, reverse, stutter, tape stop and gating in time with the song", make<dsp::TimeGateDevice>, "Rhythm", "halftime stutter gate tape stop reverse glitch" },
        { "utility", "Utility", "Gain, stereo width, bass to mono, phase and channel swap", make<dsp::UtilityDevice>, "Utility", "gain width mono stereo phase" }
    };

    return list;
}
}

const std::vector<DeviceType>& catalog()    { return types(); }
void addType (const DeviceType& type)       { types().push_back (type); }

const DeviceType* findType (std::string_view id)
{
    for (auto& type : types())
        if (type.id == id || type.storedId() == id) return &type;

    return nullptr;
}

const DeviceType* findTypeByName (std::string_view text)
{
    const auto wanted = juce::String (text.data(), text.size()).trim().toLowerCase();
    const DeviceType* partial = nullptr;
    int numPartial = 0;

    for (auto& type : types())
    {
        const juce::String id (type.id.data(), type.id.size()), name (type.name.data(), type.name.size());
        if (id == wanted || name.equalsIgnoreCase (wanted)) return &type;

        if (wanted.length() >= 3 && id.contains (wanted))
        {
            partial = &type;
            ++numPartial;
        }
    }

    if (const auto now = currentName (text); numPartial == 0 && now != text) return findTypeByName (now);
    return numPartial == 1 ? partial : nullptr;
}

std::vector<const DeviceType*> findTypesFor (std::string_view text)
{
    const auto wordsIn = [] (std::string_view s)
    {
        auto words = juce::StringArray::fromTokens (juce::String::fromUTF8 (s.data(), (int) s.size()).toLowerCase(), " ,-/.", {});
        words.removeEmptyStrings();
        return words;
    };

    const auto wanted = wordsIn (currentName (text));
    std::vector<const DeviceType*> found;

    for (auto& type : types())
    {
        const auto known = wordsIn (currentName (std::string (type.name) + " " + std::string (type.description) + " " + std::string (type.searchWords)));
        const auto isKnown = [&] (const juce::String& word) { return std::any_of (known.begin(), known.end(), [&] (auto& k) { return word.length() > 2 ? k.startsWith (word) : k == word; }); };
        if (! wanted.isEmpty() && std::all_of (wanted.begin(), wanted.end(), isKnown)) found.push_back (&type);
    }

    return found;
}
}
