#include "Starters.h"
#include "commands/PresetSound.h"
#include "dsp/core/Math.h"
#include "library/Presets.h"

namespace daw::tools
{
namespace
{
using commands::PresetSound;
using commands::StereoAudio;

constexpr double rate = PresetSound::sampleRate;

struct Hit
{
    const char* preset;
    const char* kind;                                   // its folder
    int key;                                            // in the kit
    int choke = 0;
};

constexpr Hit hits[]
{
    { "Trap Kick", "Kicks", 36 }, { "Deep Kick", "Kicks", 35 }, { "House Kick", "Kicks", 24 }, { "Hard Kick", "Kicks", 25 }, { "Dusty Kick", "Kicks", 26 },
    { "Tight Snare", "Snares", 38 }, { "Fat Snare", "Snares", 40 }, { "Crack Snare", "Snares", 27 }, { "Dusty Snare", "Snares", 28 }, { "Drill Room Snare", "Snares", 29 },
    { "Trap Clap", "Claps", 39 }, { "Wide Clap", "Claps", 30 }, { "Snap Clap", "Claps", 31 },
    { "Crisp Hat", "Hats", 42, 1 }, { "Tick Hat", "Hats", 44, 1 }, { "Soft Hat", "Hats", 32 }, { "Trap Open Hat", "Open hats", 46, 1 }, { "Long Open Hat", "Open hats", 33 },
    { "Trap Rim", "Rims", 37 }, { "Low Tom", "Toms", 41 }, { "Falling Tom", "Toms", 45 }, { "High Tom", "Toms", 48 },
    { "Conga", "Percussion", 63 }, { "High Conga", "Percussion", 62 }, { "Bongo Tap", "Percussion", 60 }, { "Wood Block", "Percussion", 76 }, { "Classic Cowbell", "Percussion", 56 }, { "Drill Perc", "Percussion", 34 }
};

/** A drum in a loop. Each character is a sixteenth: x is a hit, o a soft one, and r two quick ones. */
struct Part
{
    const char* preset;
    const char* steps;
    float gain;                                         // dB
};

struct Loop
{
    const char* name;
    double tempo, swing;                                // swing is how late every second sixteenth is, in sixteenths
    std::vector<Part> parts;
};

const std::vector<Loop>& loops()
{
    static const std::vector<Loop> list
    {
        { "Trap", 140, 0, { { "Trap Kick", "x.....x...x.....x..x......x.....", 0 }, { "Trap Clap", "........x...............x.......", -3 }, { "Crisp Hat", "x.x.x.r.x.x.xrx.x.x.x.x.x.rrx.x.", -10 }, { "Trap Open Hat", "..............x.................", -11 } } },
        { "Drill", 142, 0, { { "Hard Kick", "x..x......x.....x.....x....x....", 0 }, { "Drill Room Snare", "......x.......x.......x.....x...", -3 }, { "Tick Hat", "x..x..x..x..x.x.x..x..x..x..xrx.", -9 }, { "Drill Perc", "...o......o........o......o.....", -10 } } },
        { "Boom Bap", 90, 0.24, { { "Dusty Kick", "x......x..x.....x.x....x..x.....", 0 }, { "Dusty Snare", "....x.......x.......x.......x..o", -2 }, { "Soft Hat", "x.o.x.o.x.o.x.o.x.o.x.o.x.ooxoo.", -9 } } },
        { "House", 124, 0.08, { { "House Kick", "x...x...x...x...x...x...x...x...", 0 }, { "Wide Clap", "....x.......x.......x.......x...", -4 }, { "Trap Open Hat", "..x...x...x...x...x...x...x...x.", -11 }, { "Soft Hat", "oooooooooooooooooooooooooooooooo", -13 }, { "Conga", "...x......o..x.....x......o..xo.", -10 } } },
        { "Garage", 132, 0.3, { { "Short Knock", "x.....x...x.....x..x......x.....", 0 }, { "Tight Snare", "....x.......x.......x.......x...", -3 }, { "Crisp Hat", "..x.x.xo..x.x.x...x.x.xo..x.x.xo", -10 }, { "Trap Rim", ".......o.x.......o.....o.x....o.", -9 } } },
        { "Afro", 112, 0.1, { { "Deep Kick", "x...x...x...x...x...x...x...x...", -1 }, { "Trap Rim", "x..x..x...x.x...x..x..x...x.x...", -8 }, { "High Conga", "..x..o..x..o..x...x..o..x..o.xo.", -9 }, { "Conga", "......x.......xx......x.......xx", -8 }, { "Soft Hat", "x.xxx.xxx.xxx.xxx.xxx.xxx.xxx.xx", -13 } } }
    };
    return list;
}

Result<PresetSound> soundOf (const char* preset)
{
    const auto found = presets::find (preset, "drum");
    return found ? PresetSound::create (*found) : Result<PresetSound> (found.error());
}

/** To this peak in dB, without the silence at the end. */
void finish (StereoAudio& a, float level)
{
    float peak = 0;
    for (auto* side : { &a.left, &a.right }) for (float x : *side) peak = std::max (peak, std::abs (x));
    const float gain = dsp::dbToGain (level) / std::max (peak, 1.0e-6f);
    std::size_t end = 0;

    for (std::size_t i = 0; i < a.left.size(); ++i)
    {
        a.left[i] *= gain;
        a.right[i] *= gain;
        if (std::max (std::abs (a.left[i]), std::abs (a.right[i])) > 0.0005f) end = i;
    }

    const std::size_t fade = 480, length = std::min (a.left.size(), end + fade);
    a.left.resize (length);
    a.right.resize (length);
    for (std::size_t i = 0; i < std::min (fade, length); ++i)
        for (auto* side : { &a.left, &a.right }) (*side)[length - 1 - i] *= (float) i / (float) fade;
}

/** Two bars. What rings on past the end is added to the beginning, so that the loop has no seam. */
Result<StereoAudio> render (const Loop& loop)
{
    const double step = 60 / loop.tempo / 4;
    const auto length = (std::size_t) std::llround (32 * step * rate);
    StereoAudio all { std::vector<float> (length), std::vector<float> (length) };

    for (auto& part : loop.parts)
    {
        auto sound = soundOf (part.preset);
        if (! sound) return sound.error();
        commands::Phrase phrase;
        phrase.seconds = 32 * step + 3;

        for (int i = 0; i < 32; ++i)
        {
            const char c = part.steps[i];
            const double at = (i + (i % 2 == 1 ? loop.swing : 0)) * step;
            if (c == '.') continue;
            phrase.notes.push_back ({ at, step * 0.45, 60, c == 'o' ? 0.45f : i % 4 == 0 ? 0.9f : 0.75f });
            if (c == 'r') phrase.notes.push_back ({ at + step / 2, step * 0.45, 60, 0.6f });
        }

        const auto audio = sound->play (phrase);
        const float gain = dsp::dbToGain (part.gain);
        for (std::size_t i = 0; i < audio.left.size(); ++i)
        {
            all.left[i % length] += audio.left[i] * gain;
            all.right[i % length] += audio.right[i] * gain;
        }
    }

    float peak = 0;
    for (auto* side : { &all.left, &all.right }) for (float x : *side) peak = std::max (peak, std::abs (x));
    for (auto* side : { &all.left, &all.right }) for (float& x : *side) x *= dsp::dbToGain (-3) / peak;
    return all;
}
}

std::string wavOf (const StereoAudio& a)
{
    juce::MemoryBlock block;
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::MemoryOutputStream> (block, false);
    auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (2).withBitsPerSample (24));
    const float* channels[] { a.left.data(), a.right.data() };
    writer->writeFromFloatArrays (channels, 2, (int) a.left.size());
    writer.reset();
    return { static_cast<const char*> (block.getData()), block.getSize() };
}

Status writeStarters (const std::filesystem::path& packs)
{
    auto pack = sampled::PackWriter::create (packs, "starter-drums", true, "Starter drums");
    if (! pack) return pack.error();
    std::string kit = "<global> loop_mode=one_shot pitch_keytrack=0 amp_veltrack=70 global_volume=-3\n";

    for (auto& hit : hits)
    {
        auto sound = soundOf (hit.preset);
        if (! sound) return sound.error();
        auto audio = sound->play ({ { { 0, 0.5, 60, 1.0f } }, 4 });
        finish (audio, -1);
        const auto path = "One-shots/" + std::string (hit.kind) + "/" + hit.preset + ".wav";
        if (auto status = pack->write (path, wavOf (audio)); ! status) return status;
        kit += "<region> sample=" + path + "\nkey=" + std::to_string (hit.key) + (hit.choke > 0 ? " group=1 off_by=1" : "") + "\n";
    }

    for (auto& loop : loops())
    {
        const auto audio = render (loop);
        if (! audio) return audio.error();
        const auto path = "Loops/" + std::string (loop.name) + " " + std::to_string ((int) loop.tempo) + "bpm.wav";
        if (auto status = pack->write (path, wavOf (*audio)); ! status) return status;
    }

    if (auto status = pack->write ("Starter Kit.sfz", kit); ! status) return status;
    if (auto status = pack->write ("LICENCES/starter-drums.txt", "Made with the drum synth of this application. Use them for anything, without credit.\n"); ! status) return status;
    pack->add (sampled::Sound { {}, "Starter Kit", "drums", "trap house synthetic", {}, {} }, "Starter Kit.sfz");
    pack->add (sampled::Credit { "Starter drums", {}, "CC0-1.0", {}, {} }, "LICENCES/starter-drums.txt");
    const auto id = pack->finish();
    return id ? Status (Ok {}) : Status (id.error());
}
}
