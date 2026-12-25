#include "Starters.h"
#include "commands/PresetSound.h"
#include "commands/Session.h"
#include "dsp/core/Math.h"
#include "engine/EngineHost.h"
#include "engine/Export.h"
#include "library/Presets.h"
#include "library/ReadyPatterns.h"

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
    int key = -1;                                       // in the kit, if it is in there
    int choke = 0;
};

constexpr Hit hits[]
{
    { "Trap Kick", "Kicks", 36 }, { "Deep Kick", "Kicks", 35 }, { "House Kick", "Kicks", 24 }, { "Hard Kick", "Kicks", 25 }, { "Dusty Kick", "Kicks", 26 },
    { "Tight Snare", "Snares", 38 }, { "Fat Snare", "Snares", 40 }, { "Crack Snare", "Snares", 27 }, { "Dusty Snare", "Snares", 28 }, { "Drill Room Snare", "Snares", 29 },
    { "Trap Clap", "Claps", 39 }, { "Wide Clap", "Claps", 30 }, { "Snap Clap", "Claps", 31 },
    { "Crisp Hat", "Hats", 42, 1 }, { "Tick Hat", "Hats", 44, 1 }, { "Soft Hat", "Hats", 32 }, { "Trap Open Hat", "Open hats", 46, 1 }, { "Long Open Hat", "Open hats", 33 },
    { "Trap Rim", "Rims", 37 }, { "Low Tom", "Toms", 41 }, { "Falling Tom", "Toms", 45 }, { "High Tom", "Toms", 48 },
    { "Conga", "Percussion", 63 }, { "High Conga", "Percussion", 62 }, { "Bongo Tap", "Percussion", 60 }, { "Wood Block", "Percussion", 76 }, { "Classic Cowbell", "Percussion", 56 }, { "Drill Perc", "Percussion", 34 },

    { "Clean Kick", "Kicks" }, { "Short Knock", "Kicks" }, { "Break Snare", "Snares" }, { "Brush Snare", "Snares" }, { "Dark Clap", "Claps" }, { "Room Clap", "Claps" }, { "Tight Clap", "Claps" },
    { "Metal Hat", "Hats" }, { "Sizzle Hat", "Hats" }, { "Dark Open Hat", "Open hats" }, { "Short Open Hat", "Open hats" }, { "Clean Rim", "Rims" }, { "Click Rim", "Rims" }, { "Low Rim", "Rims" },
    { "Room Tom", "Toms" }, { "Trap Tom", "Toms" }, { "Dub Perc", "Percussion" }, { "Low Cowbell", "Percussion" }, { "Muted Cowbell", "Percussion" }, { "Phonk Cowbell", "Percussion" }
};

/** What is played for as long as its own phrase, on one note. */
struct Shot { const char* preset; const char* kind; };

constexpr Shot shots[]
{
    { "Clean 808", "808s" }, { "Punch 808", "808s" }, { "Dirty 808", "808s" }, { "Long 808", "808s" }, { "Short 808", "808s" }, { "Torn 808", "808s" }, { "Warm 808", "808s" },
    { "Noise Riser", "FX/Risers" }, { "Tone Riser", "FX/Risers" }, { "Grain Riser", "FX/Risers" }, { "Rising Ratios", "FX/Risers" }, { "Reverse Swell", "FX/Risers" }, { "Backward Gong", "FX/Risers" },
    { "Down Sweep", "FX/Falls" }, { "Falling Noise", "FX/Falls" }, { "Spark Fall", "FX/Falls" },
    { "Low Impact", "FX/Impacts" }, { "Deep Impact", "FX/Impacts" }, { "Steel Door", "FX/Impacts" }, { "Laser Zap", "FX/Zaps" }, { "Ray Gun", "FX/Zaps" }, { "Dub Siren", "FX/Zaps" }
};

/** Styles of the ready patterns that have loops here. A loop in 3/4 or 6/8 would be taken for another tempo by most programs. */
constexpr const char* styles[] { "Afro", "Drill", "Drum and Bass", "Eighties", "Funk", "Garage", "Hip Hop", "House", "Latin", "Lo-fi", "Pop", "RnB", "Techno", "Trap" };



/** By its whole name, whatever device it is for. */
Result<presets::Preset> presetOf (const std::string& name)
{
    const auto all = presets::all();
    const auto found = std::ranges::find (all, name, &presets::Preset::name);
    return found != all.end() ? Result<presets::Preset> (*found) : Error { "there is no preset called " + name };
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

/** A ready pattern with its own sound at its own tempo, as an export makes it. What rings on past the end is added to
    the beginning, so that the loop has no seam. */
Status writeLoop (te::Engine& engine, const library::ReadyPattern& pattern, const juce::File& destination)
{
    commands::Session session (createProject (engine));
    const auto done = session.run ("song.tempo = " + std::to_string ((int) pattern.tempo) + (pattern.key.empty() ? "" : "; song.key = '" + pattern.key + "'") + "; pattern.use('" + pattern.name + "', at=1)", {});
    if (! done) return done.error();

    ExportOptions options;
    options.file = destination;
    options.bitDepth = 16;
    options.ending = ExportOptions::Ending::wrap;
    options.level = ExportOptions::Level::fullPeak;
    const auto job = Export::create (session.project(), options);
    if (! job) return job.error();
    return (*job)->renderNow();
}

/** Such as "House Chords 124bpm Cm", which programs understand. */
std::string loopName (const library::ReadyPattern& pattern)
{
    const auto isMinor = pattern.key.ends_with ("m") || pattern.key.ends_with ("dorian");
    const auto key = pattern.key.empty() ? "" : " " + pattern.key.substr (0, pattern.key.find_first_of (" m")) + (isMinor ? "m" : "");
    return pattern.name + " " + std::to_string ((int) pattern.tempo) + "bpm" + key;
}

Status writeLoops (sampled::PackWriter& pack)
{
    const auto engine = createEngine ("daw-sounds");
    const juce::TemporaryFile temporary (".flac");

    for (auto& pattern : library::readyPatterns())
    {
        const bool isChosen = pattern.role != "fill" && std::ranges::any_of (styles, [&] (std::string_view style) { return pattern.name.starts_with (style); });
        if (! isChosen) continue;
        if (auto status = writeLoop (*engine, pattern, temporary.getFile()); ! status) return Error { pattern.name + ": " + status.error().message };

        juce::MemoryBlock audio;
        if (! temporary.getFile().loadFileAsData (audio)) return Error { pattern.name + " could not be read back" };
        const auto folder = juce::String (pattern.kind).replaceSection (0, 1, juce::String (pattern.kind).substring (0, 1).toUpperCase()).toStdString();
        if (auto status = pack.write ("Loops/" + folder + "/" + loopName (pattern) + ".flac", { static_cast<const char*> (audio.getData()), audio.getSize() }); ! status) return status;
    }
    return Ok {};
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
    auto pack = sampled::PackWriter::create (packs, "starter-drums", true, "Starter samples");
    if (! pack) return pack.error();
    std::string kit = "<global> loop_mode=one_shot pitch_keytrack=0 amp_veltrack=70 global_volume=-3\n";

    for (auto& hit : hits)
    {
        const auto preset = presetOf (hit.preset);
        if (! preset) return preset.error();
        auto sound = PresetSound::create (*preset);
        if (! sound) return sound.error();
        auto audio = sound->play ({ { { 0, 0.5, 60, 1.0f } }, 4 });
        finish (audio, -1);
        const auto path = "One-shots/" + std::string (hit.kind) + "/" + hit.preset + ".wav";
        if (auto status = pack->write (path, wavOf (audio)); ! status) return status;
        if (hit.key >= 0) kit += "<region> sample=" + path + "\nkey=" + std::to_string (hit.key) + (hit.choke > 0 ? " group=1 off_by=1" : "") + "\n";
    }

    for (auto& shot : shots)
    {
        const auto preset = presetOf (shot.preset);
        if (! preset) return preset.error();
        auto sound = PresetSound::create (*preset);
        if (! sound) return sound.error();

        // One C, held for as long as its own phrase, so that whoever tunes it knows where it is.
        const auto own = commands::phraseFor (*preset);
        const bool isBass = std::string_view (shot.kind) == "808s";
        const double held = isBass ? 2 : own.notes.empty() ? 2 : own.notes.front().length;
        auto audio = sound->play ({ { { 0, held, isBass ? 36.0f : 60.0f, 1.0f } }, held + 5 });
        finish (audio, -1);
        if (auto status = pack->write ("One-shots/" + std::string (shot.kind) + "/" + shot.preset + (isBass ? " C" : "") + ".wav", wavOf (audio)); ! status) return status;
    }

    if (auto status = writeLoops (*pack); ! status) return status;
    if (auto status = pack->write ("Starter Kit.sfz", kit); ! status) return status;
    if (auto status = pack->write ("LICENSES/starter-drums.txt", "Made with the instruments of this application. Use them for anything, without credit.\n"); ! status) return status;
    pack->add (sampled::Sound { {}, "Starter Kit", "drums", "trap house synthetic", {}, {} }, "Starter Kit.sfz");
    pack->add (sampled::Credit { "Starter samples", {}, "CC0-1.0", {}, {} }, "LICENSES/starter-drums.txt");
    const auto id = pack->finish();
    return id ? Status (Ok {}) : Status (id.error());
}
}
