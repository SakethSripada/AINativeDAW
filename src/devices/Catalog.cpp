#include "Catalog.h"
#include "dsp/devices/arp/ArpDevice.h"
#include "dsp/devices/bass808/Bass808.h"
#include "dsp/devices/chord/ChordDevice.h"
#include "dsp/devices/compressor/CompressorDevice.h"
#include "dsp/devices/delay/DelayDevice.h"
#include "dsp/devices/drum/DrumDevice.h"
#include "dsp/devices/eq/EqDevice.h"
#include "dsp/devices/filter/FilterDevice.h"
#include "dsp/devices/humanise/HumaniseDevice.h"
#include "dsp/devices/limiter/LimiterDevice.h"
#include "dsp/devices/noteecho/NoteEchoDevice.h"
#include "dsp/devices/reverb/ReverbDevice.h"
#include "dsp/devices/sampler/Sampler.h"
#include "dsp/devices/saturator/SaturatorDevice.h"
#include "dsp/devices/scale/ScaleDevice.h"
#include "dsp/devices/slicer/Slicer.h"
#include "dsp/devices/timegate/TimeGateDevice.h"
#include "dsp/devices/utility/UtilityDevice.h"
#include "dsp/devices/wavetable/WavetableDevice.h"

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
    if (sample != nullptr) source = dsp::SliceSource::analyse (sample);
    return [source] (dsp::Processor& device) { static_cast<dsp::SlicerDevice&> (device).setSource (source); };
}

std::vector<DeviceType>& types()
{
    static std::vector<DeviceType> list
    {
        { "bass808", "808 Bass", "Bass drum synth with slides, punch, drive and long decays", make<dsp::Bass808Device>, "drums", "bass sub kick trap drill" },
        { "drum", "Drum Synth", "One drum per device: kick, snare, clap, hats, rim, tom, perc or cowbell", make<dsp::DrumDevice>, "drums", "kick snare clap hat hihat percussion machine" },
        { "sampler", "Sampler", "Plays samples: one-shots, 808s, loops and multisampled instruments", make<dsp::SamplerDevice>, "sampler", "sample one-shot multisample", prepareForSampler },
        { "slicer", "Slicer", "Cuts a loop into slices and puts each on its own key", make<dsp::SlicerDevice>, "sampler", "chop loop break", prepareForSlicer },
        { "wavetable", "Wavetable", "Synth with two unison wavetable oscillators, two filters and a modulation matrix", make<dsp::WavetableDevice>, "synth", "synthesizer lead pad bass pluck keys" },
        { "arp", "Arpeggiator", "Plays the notes of held chords one after the other, in time with the song", make<dsp::ArpDevice>, "notes", "arpeggio pattern sequence note effect midi" },
        { "chord", "Chord", "Turns single notes into chords, also those of the song's key, and strums them", make<dsp::ChordDevice>, "notes", "chords harmony strum note effect midi" },
        { "scale", "Scale", "Keeps notes in a key and moves them by its steps", make<dsp::ScaleDevice>, "notes", "key quantize transpose pitch note effect midi" },
        { "humanise", "Humanise", "Makes timing, velocity and length of notes a little uneven, as if played by hand", make<dsp::HumaniseDevice>, "notes", "humanize random feel groove velocity chance note effect midi" },
        { "noteecho", "Note Echo", "Repeats notes in time with the song, softer or at other pitches each time", make<dsp::NoteEchoDevice>, "notes", "delay repeat ratchet note effect midi" },
        { "eq", "Parametric EQ", "Shapes tone with up to 24 bands, which can also react to level", make<dsp::EqDevice>, "eq and filter", "equalizer tone low cut high shelf" },
        { "compressor", "Compressor", "Evens out level, adds punch or glue, or ducks to a sidechain", make<dsp::CompressorDevice>, "dynamics", "glue punch sidechain ducking pump" },
        { "limiter", "Limiter", "Raises loudness while keeping peaks under a ceiling", make<dsp::LimiterDevice>, "dynamics", "loudness master maximizer brickwall" },
        { "saturator", "Saturator", "Adds warmth, harmonics or heavy distortion", make<dsp::SaturatorDevice>, "distortion", "overdrive fuzz tube tape warmth" },
        { "filter", "Filter", "Low-pass, high-pass, comb and vowel filters that can move by themselves", make<dsp::FilterDevice>, "eq and filter", "lowpass highpass wah vowel sweep" },
        { "delay", "Delay", "Stereo, ping-pong and mid/side echoes in time with the song", make<dsp::DelayDevice>, "space", "echo dub ping-pong" },
        { "reverb", "Reverb", "Rooms, halls, plates and long ambient spaces", make<dsp::ReverbDevice>, "space", "room hall plate ambience" },
        { "timegate", "Time Gate", "Half-time, reverse, stutter, tape stop and gating in time with the song", make<dsp::TimeGateDevice>, "rhythm", "halftime stutter gate tape stop reverse glitch" },
        { "utility", "Utility", "Gain, stereo width, bass to mono, phase and channel swap", make<dsp::UtilityDevice>, "utility", "gain width mono stereo phase" }
    };

    return list;
}
}

const std::vector<DeviceType>& catalog()    { return types(); }
void addType (const DeviceType& type)       { types().push_back (type); }

const DeviceType* findType (std::string_view id)
{
    for (auto& type : types())
        if (type.id == id) return &type;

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

    return numPartial == 1 ? partial : nullptr;
}
}
