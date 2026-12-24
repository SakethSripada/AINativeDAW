#include "Catalog.h"
#include "devices/TableFile.h"
#include "dsp/devices/bass808/Bass808.h"
#include "dsp/devices/clipper/ClipperDevice.h"
#include "dsp/devices/compressor/CompressorDevice.h"
#include "dsp/devices/crush/CrushDevice.h"
#include "dsp/devices/deesser/DeesserDevice.h"
#include "dsp/devices/delay/DelayDevice.h"
#include "dsp/devices/drum/DrumDevice.h"
#include "dsp/devices/eq/EqDevice.h"
#include "dsp/devices/filter/FilterDevice.h"
#include "dsp/devices/gate/GateDevice.h"
#include "dsp/devices/limiter/LimiterDevice.h"
#include "dsp/devices/modulation/ModulationDevice.h"
#include "dsp/devices/multiband/MultibandDevice.h"
#include "dsp/devices/reverb/ReverbDevice.h"
#include "dsp/devices/sampler/Sampler.h"
#include "dsp/devices/saturator/SaturatorDevice.h"
#include "dsp/devices/shifter/ShifterDevice.h"
#include "dsp/devices/slicer/Slicer.h"
#include "dsp/devices/timegate/TimeGateDevice.h"
#include "dsp/devices/transient/TransientDevice.h"
#include "dsp/devices/utility/UtilityDevice.h"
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
    if (sample != nullptr) source = dsp::SliceSource::analyse (sample);
    return [source] (dsp::Processor& device) { static_cast<dsp::SlicerDevice&> (device).setSource (source); };
}

std::vector<DeviceType>& types()
{
    static std::vector<DeviceType> list
    {
        { "bass808", "808 Bass", "Bass drum synth with slides, punch, drive and long decays", make<dsp::Bass808Device>, "drums", "bass sub kick trap drill" },
        { "drum", "Drum Synth", "One drum per device: kick, snare, clap, hats, rim, tom, perc or cowbell", make<dsp::DrumDevice>, "drums", "kick snare clap hat hihat percussion machine" },
        { "sampler", "Sampler", "Plays one sample across the keys: one-shots, 808s and loops", make<dsp::SamplerDevice>, "sampler", "sample one-shot", prepareForSampler },
        { "slicer", "Slicer", "Cuts a loop into slices and puts each on its own key", make<dsp::SlicerDevice>, "sampler", "chop loop break", prepareForSlicer },
        { "wavetable", "Synth", "Two unison wavetable oscillators, a sub and noise through two filters, with envelopes, LFOs and connections between them", [] () -> std::unique_ptr<dsp::Processor> { return std::make_unique<dsp::WavetableDevice> (readTableFile); }, "synth", "synthesizer lead pad bass pluck keys" },
        { "instrument", "Instrument", "Plays recorded pianos, guitars, basses, drum kits and orchestras from sound packs", make<sampled::InstrumentDevice>, "synth", "recorded multisample piano keys guitar strings brass sfz soundfont" },
        { "eq", "Parametric EQ", "Shapes tone with up to 24 bands, which can also react to level", make<dsp::EqDevice>, "eq and filter", "equalizer tone low cut high shelf" },
        { "compressor", "Compressor", "Evens out level, adds punch or glue, or ducks to a sidechain", make<dsp::CompressorDevice>, "dynamics", "glue punch sidechain ducking pump" },
        { "limiter", "Limiter", "Raises loudness while keeping peaks under a ceiling", make<dsp::LimiterDevice>, "dynamics", "loudness master maximizer brickwall" },
        { "multiband", "Multiband", "Evens out lows, mids and highs separately, or lifts quiet detail in each", make<dsp::MultibandDevice>, "dynamics", "multiband compressor upward loud master" },
        { "gate", "Gate", "Mutes what is quieter than a threshold, expands, or opens to notes", make<dsp::GateDevice>, "dynamics", "noise gate expander ducker trance" },
        { "transient", "Transient Shaper", "Gives hits more or less attack and ring, however loud they are", make<dsp::TransientDevice>, "dynamics", "punch attack sustain snap drums designer" },
        { "deesser", "De-esser", "Turns down S sounds and leaves the rest of the voice alone", make<dsp::DeesserDevice>, "dynamics", "vocal sibilance hiss harsh" },
        { "clipper", "Clipper", "Cuts peaks off at a ceiling, for loud drums, 808s and masters", make<dsp::ClipperDevice>, "dynamics", "hard clip soft clip loudness drums master" },
        { "saturator", "Saturator", "Adds warmth, harmonics or heavy distortion", make<dsp::SaturatorDevice>, "distortion", "overdrive fuzz tube tape warmth" },
        { "filter", "Filter", "Low-pass, high-pass, comb and vowel filters that can move by themselves", make<dsp::FilterDevice>, "eq and filter", "lowpass highpass wah vowel sweep" },
        { "crush", "Crush", "Lowers the bits and the sample rate, from a soft grain to broken toys", make<dsp::CrushDevice>, "distortion", "bitcrusher bit crusher downsample decimator sample rate reduction lofi 8-bit 12-bit retro" },
        { "modulation", "Modulation", "Chorus, ensemble, flanger, phaser, vibrato, tremolo, rotary speaker and doubler", make<dsp::ModulationDevice>, "modulation", "chorus ensemble dimension flanger phaser vibrato tremolo harmonic autopan auto-pan pan rotary organ speaker doubler adt widen" },
        { "shifter", "Shifter", "Moves all tones by the same number of hertz, or rings them like a bell", make<dsp::ShifterDevice>, "modulation", "frequency shifter ring modulator ringmod metallic robot barber pole" },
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
