#include "SoundKinds.h"
#include "devices/Catalog.h"
#include "library/PresetFacts.h"
#include "library/PresetWords.h"
#include "notation/Pitch.h"
#include "sampled/SfzText.h"

namespace daw::library
{
namespace
{
constexpr SoundKind kindList[]
{
    { "drums", "Drums" }, { "bass", "Bass" }, { "keys", "Keys" }, { "synth", "Synth" }, { "strings", "Guitar and strings" }, { "brass", "Brass and winds" },
    { "voice", "Voice and choir" }, { "textures", "Textures and FX" }, { effectKind, "Effects" }
};

struct Named { std::string_view word, kind, second, track; };

/** Instruments that a category says too little about. What is longer comes before what it contains. */
constexpr Named instruments[]
{
    { "electric piano", "keys", "electric piano", "Electric piano" }, { "electric grand", "keys", "electric piano", "Electric piano" }, { "ep", "keys", "electric piano", "Electric piano" },
    { "thumb piano", "keys", "mallet", "Thumb piano" }, { "harpsichord", "keys", "harpsichord", "Harpsichord" }, { "clavinet", "keys", "clav", "Clav" }, { "piano", "keys", "piano", "Piano" }, { "grand", "keys", "piano", "Piano" },
    { "accordion", "keys", "accordion", "Accordion" }, { "bandoneon", "keys", "accordion", "Bandoneon" }, { "harmonica", "brass", "winds", "Harmonica" },
    { "choir", "voice", "choir", "Choir" }, { "oohs", "voice", "choir", "Choir" }, { "vox", "voice", "solo", "Voice" }, { "voice", "voice", "solo", "Voice" },
    { "steel drums", "keys", "mallet", "Steel drums" }, { "tinker bell", "keys", "bell", "Bell" }, { "timpani", "drums", "perc", "Timpani" },
    { "kalimba", "keys", "mallet", "Kalimba" }, { "marimba", "keys", "mallet", "Marimba" }, { "xylophone", "keys", "mallet", "Xylophone" }, { "vibraphone", "keys", "mallet", "Vibraphone" },
    { "glockenspiel", "keys", "mallet", "Glockenspiel" }, { "celesta", "keys", "mallet", "Celesta" },
    { "guitar", "strings", "guitar", "Guitar" }, { "nylon", "strings", "guitar", "Guitar" }, { "ukulele", "strings", "guitar", "Ukulele" }, { "mandolin", "strings", "guitar", "Mandolin" },
    { "banjo", "strings", "guitar", "Banjo" }, { "harp", "strings", "plucked", "Harp" }, { "koto", "strings", "plucked", "Koto" }, { "shamisen", "strings", "plucked", "Shamisen" },
    { "sitar", "strings", "plucked", "Sitar" }, { "dulcimer", "strings", "plucked", "Dulcimer" },
    { "violin", "strings", "solo", "Violin" }, { "fiddle", "strings", "solo", "Fiddle" }, { "viola", "strings", "solo", "Viola" }, { "cello", "strings", "solo", "Cello" }, { "contrabass", "strings", "solo", "Contrabass" },
    { "flute", "brass", "winds", "Flute" }, { "sax", "brass", "winds", "Sax" }, { "clarinet", "brass", "winds", "Clarinet" }, { "oboe", "brass", "winds", "Oboe" }, { "bassoon", "brass", "winds", "Bassoon" },
    { "english horn", "brass", "winds", "English horn" }, { "bagpipe", "brass", "winds", "Bagpipe" }, { "shenai", "brass", "winds", "Shenai" },
    { "trumpet", "brass", "solo", "Trumpet" }, { "trombone", "brass", "solo", "Trombone" }, { "tuba", "brass", "solo", "Tuba" }, { "horns", "brass", "section", "Horns" }
};

/** By the first word of a preset's category, or that of a pack. An empty track name stands for the second word. */
constexpr Named categories[]
{
    { "bass", "bass", {}, "Bass" }, { "lead", "synth", "lead", "Lead" }, { "pluck", "synth", "pluck", "Pluck" }, { "bell", "keys", "bell", "Bell" }, { "keys", "keys", {}, "Keys" },
    { "chords", "synth", "chords", "Chords" }, { "pad", "synth", "pad", "Pad" }, { "strings", "strings", {}, "Strings" }, { "brass", "brass", {}, "Brass" }, { "vocal", "voice", {}, "Voice" },
    { "texture", "textures", "texture", "Texture" }, { "film", "textures", "film", "Texture" }, { "fx", "textures", "fx", "FX" }, { "drum", "drums", {}, {} },
    { "guitar", "strings", "guitar", "Guitar" }, { "winds", "brass", "winds", "Winds" }, { "world", "strings", "world", "World" }
};

/** Kinds of a category that belong elsewhere or are called by their own name. */
constexpr Named special[]
{
    { "pluck string", "strings", "plucked", "Pluck" }, { "strings plucked", "strings", "plucked", "Pluck" }, { "pluck mallet", "keys", "mallet", "Mallet" }, { "vocal choir", "voice", "choir", "Choir" }, { "drum kit", "drums", "kit", "Drums" },
    { "drum perc", "drums", "perc", "Percussion" }, { "keys electric piano", "keys", "electric piano", "Electric piano" }, { "keys organ", "keys", "organ", "Organ" },
    { "keys clav", "keys", "clav", "Clav" }, { "keys piano", "keys", "piano", "Piano" }
};

/** By the types of SoundName.h that aren't a kind of drum. */
constexpr Named samples[]
{
    { "drums", "drums", {}, "Drums" }, { "808", "bass", "808", "Bass" }, { "bass", "bass", {}, "Bass" }, { "keys", "keys", {}, "Keys" }, { "bell", "keys", "bell", "Bell" },
    { "guitar", "strings", "guitar", "Guitar" }, { "strings", "strings", {}, "Strings" }, { "brass", "brass", {}, "Brass" }, { "wind", "brass", "winds", "Winds" },
    { "pad", "synth", "pad", "Pad" }, { "lead", "synth", "lead", "Lead" }, { "pluck", "synth", "pluck", "Pluck" }, { "synth", "synth", {}, "Synth" }, { "chords", "synth", "chords", "Chords" },
    { "melody", "synth", {}, "Melody" }, { "vocal", "voice", {}, "Voice" }, { "fx", "textures", "fx", "FX" }
};

SoundPlace toPlace (const Named& n)     { return { std::string (n.kind), std::string (n.second), std::string (n.track) }; }

bool hasWord (const std::string& name, std::string_view word)
{
    auto lower = " " + name + " ";
    std::ranges::transform (lower, lower.begin(), [] (unsigned char c) { return (char) std::tolower (c); });
    return lower.find (" " + std::string (word) + " ") != std::string::npos;
}

std::string capitalized (std::string text)
{
    if (! text.empty()) text[0] = (char) std::toupper ((unsigned char) text[0]);
    return text;
}
}

std::span<const SoundKind> soundKinds()     { return kindList; }

SoundPlace placeOf (const presets::Preset& p)
{
    if (! presets::playsNotes (p)) return { std::string (effectKind), presets::categoryOf (p), {} };
    const auto category = presets::categoryOf (p), second = presets::kindOf (p);

    // The name of a synth's sound can be anything, but a recording is called what it is.
    const bool isNamed = p.device == "instrument" || p.category == "pluck string" || p.category == "pluck mallet";
    if (isNamed && category != "drum" && category != "bass" && category != "fx")
        if (const auto* n = std::ranges::find_if (instruments, [&] (auto& i) { return hasWord (p.name, i.word); }); n != std::end (instruments)) return toPlace (*n);
    if (category == "drum" && p.device == "instrument")
        for (auto* word : { "steel drums", "tinker bell", "timpani" })
            if (hasWord (p.name, word)) return toPlace (*std::ranges::find (instruments, word, &Named::word));

    if (const auto* n = std::ranges::find (special, p.category, &Named::word); n != std::end (special)) return toPlace (*n);
    if (const auto* n = std::ranges::find (categories, category, &Named::word); n != std::end (categories))
    {
        auto place = toPlace (*n);
        if (place.second.empty()) place.second = second;
        if (place.track.empty()) place.track = second.empty() ? "Drum" : capitalized (second);
        return place;
    }

    // One that nobody sorted: what its device is for.
    if (p.device == "bass808") return { "bass", "808", "Bass" };
    if (p.device == "kit")     return { "drums", "kit", "Drums" };
    if (p.device == "drum")    return { "drums", {}, "Drum" };
    if (p.device == "epiano")  return { "keys", "electric piano", "Electric piano" };
    if (p.device == "organ")   return { "keys", "organ", "Organ" };
    if (p.device == "mallet")  return { "keys", "mallet", "Mallet" };
    return { "synth", {}, "Synth" };
}

SoundPlace placeOfSample (const juce::File& file)
{
    const auto name = file.getFileNameWithoutExtension();
    const auto type = factsFrom (file.getParentDirectory().getFileName() + "/" + name).type;
    if (type.empty()) return { {}, {}, name.toStdString() };
    if (const auto* n = std::ranges::find (samples, type, &Named::word); n != std::end (samples)) return toPlace (*n);
    return { "drums", type, type == "perc" ? "Percussion" : capitalized (type) };
}

presets::Preset presetFor (const sampled::Sound& sound)
{
    static constexpr std::pair<std::string_view, std::string_view> sameThing[]
    {
        { "drums", "drum kit" }, { "percussion", "drum perc" }, { "organ", "keys organ" }
    };

    const auto* known = std::ranges::find (sameThing, sound.category, &std::pair<std::string_view, std::string_view>::first);
    presets::Preset p;
    p.name = sound.name;
    p.device = "instrument";
    p.category = known != std::end (sameThing) ? std::string (known->second) : sound.category;
    p.tags = sound.words;
    p.settings = { { "sound", sound.id } };
    p.isFactory = true;

    // A pack can have drums among its strings, where an orchestra has them.
    if (placeOf (p).kind != "drums") return p;
    if (presets::categoryOf (p) != "drum") p.category = "drum perc";

    // Drums that are laid out in their own way are silent where others have their first one.
    if (const auto text = sampled::readSfz (sound.file, sound.folder); text && text->ownKeys.any())
        if (const int usual = p.category == "drum kit" ? 36 : 60; ! text->ownKeys[(std::size_t) usual])
            for (int key = 0; key < 128 && p.note.empty(); ++key) if (text->ownKeys[(std::size_t) key]) p.note = notation::printPitch (key);

    return p;
}
}
