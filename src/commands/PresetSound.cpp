#include "PresetSound.h"
#include "base/OldNames.h"
#include "commands/DeviceCommands.h"
#include "commands/NoteRun.h"
#include "commands/Values.h"
#include "devices/Catalog.h"
#include "library/PresetWords.h"
#include "modulation/Modulator.h"
#include "notation/Pitch.h"
#include "sampled/Packs.h"
#include <cmath>
#include <ctime>
#include <map>
#include <set>

namespace daw::commands
{
namespace
{
using presets::Preset;

Result<float> valueOf (const dsp::ParameterInfo& info, const std::string& text)
{
    const auto wrong = [&] { return Error { std::string (info.id) + " can't be '" + text + "'" }; };

    if (! info.choices.empty())
    {
        for (std::size_t i = 0; i < info.choices.size(); ++i)
            if (juce::String (info.choices[i].data(), info.choices[i].size()).equalsIgnoreCase (juce::String::fromUTF8 (text.c_str()))) return (float) i;

        const auto now = currentName (text);
        return now != text ? valueOf (info, now) : wrong();
    }

    const auto value = parseNumber (text, toUnit (info.unit));
    if (! value) return value.error();
    const auto margin = std::abs (info.max - info.min) * 1.0e-6;        // 0.1f is more than 0.1
    if (*value < info.min - margin || *value > info.max + margin) return wrong();
    return std::clamp ((float) *value, info.min, info.max);
}

std::optional<std::size_t> indexOf (const dsp::Processor& device, std::string_view setting)
{
    const auto table = device.parameters();
    for (std::size_t i = 0; i < table.size(); ++i)
        if (table[i].id == setting) return i;
    return {};
}

/** The device's text of this name, such as a curve. */
std::optional<std::size_t> textOf (const dsp::Processor& device, std::string_view setting)
{
    const auto table = device.data();
    for (std::size_t i = 0; i < table.size(); ++i)
        if (table[i].id == setting) return i;
    return {};
}

Result<std::shared_ptr<const dsp::PreparedData>> prepared (const dsp::Processor& device, std::size_t index, const std::string& text)
{
    auto result = device.prepareData (index, text);
    if (result.data == nullptr) return Error { std::string (device.data()[index].id) + ": " + result.error };
    return std::move (result.data);
}

struct TypeFacts
{
    bool isInstrument = false, changesNotes = false;
    std::string soundSetting;                           // which names a recorded sound that has to be installed
};

/** Lists ask this of every preset, and making a device isn't cheap. */
const TypeFacts& factsOf (const std::string& type)
{
    static const auto known = []
    {
        std::map<std::string, TypeFacts> all;
        for (auto& t : devices::catalog())
        {
            const auto device = t.create();
            auto& facts = all[std::string (t.id)];
            facts.isInstrument = device->isInstrument();
            facts.changesNotes = device->changesNotes();
            for (auto& info : device->data()) if (info.kind == dsp::DataInfo::Kind::installed) facts.soundSetting = info.id;
        }
        return all;
    }();

    static const TypeFacts none;
    const auto found = known.find (type);
    return found != known.end() ? found->second : none;
}

Phrase hits (float pitch)       { return { { { 0, 0.5, pitch }, { 1, 0.5, pitch }, { 2, 0.5, pitch, 0.5f } } }; }

/** One bar at 120 BPM with the keys that every kit has. */
Phrase beat()
{
    constexpr float kick = 36, snare = 38, hat = 42, openHat = 46;
    Phrase p { { { 0, 0.2, kick }, { 1.25, 0.2, kick }, { 0.5, 0.2, snare }, { 1.5, 0.2, snare }, { 1.75, 0.2, openHat } } };
    for (int i = 0; i < 7; ++i) p.notes.push_back ({ i * 0.25, 0.1, hat, i % 2 == 0 ? 0.8f : 0.5f });
    return p;
}

Phrase bassLine()               { return { { { 0, 0.9, 29 }, { 1, 0.4, 29 }, { 1.5, 0.9, 32 }, { 2.3, 0.9, 27 } } }; }

Phrase sixteenths()
{
    Phrase p;
    constexpr float pitches[] { 33, 33, 45, 33, 36, 40, 33, 45, 33, 33, 31, 33 };
    for (int i = 0; i < 12; ++i)
        p.notes.push_back ({ i * 0.125, i == 1 || i == 5 ? 0.2 : 0.12, pitches[i], i == 0 || i == 4 || i == 7 || i == 10 ? 1.0f : 0.6f });
    return p;
}

Phrase twoChords()
{
    Phrase p;
    for (float pitch : { 53.0f, 56.0f, 60.0f, 63.0f }) p.notes.push_back ({ 0, 1.8, pitch });
    for (float pitch : { 51.0f, 55.0f, 58.0f, 62.0f }) p.notes.push_back ({ 2, 0.9, pitch });
    return p;
}

Phrase melody()                 { return { { { 0, 0.23, 72 }, { 0.25, 0.23, 75 }, { 0.5, 0.45, 77 }, { 1, 0.23, 79 }, { 1.25, 0.7, 72 }, { 2, 0.9, 68 } } }; }
Phrase everyKey()
{
    Phrase p;
    for (int i = 0; i < 12; ++i) p.notes.push_back ({ i * 0.25, 0.23, 60.0f + (float) i });
    return p;
}

Phrase drone()                  { return { { { 0, 3.5, 48 }, { 0, 3.5, 55 } } }; }
Phrase oneNote (float pitch, double seconds)    { return { { { 0, seconds, pitch } }, 4 }; }

/** Long enough for a pattern of two bars, and with a key that starts between two steps. */
Phrase heldChords()
{
    Phrase p;
    for (float pitch : { 60.0f, 63.0f, 67.0f }) p.notes.push_back ({ 0, 1.95, pitch });
    for (float pitch : { 56.0f, 60.0f, 63.0f }) p.notes.push_back ({ 2, 1.2, pitch, 0.6f });
    return p;
}

Phrase phraseOf (const std::string& category, const std::string& kind)
{
    if (kind == "arp")                                  return heldChords();
    if (kind == "strum")                                return melody();
    if (category == "bass")                             return kind == "acid" ? sixteenths() : kind == "rumble" ? hits (36) : bassLine();
    if (category == "lead" || category == "pluck" || category == "bell") return melody();
    if (category == "keys" || category == "chords" || category == "pad" || category == "brass") return twoChords();
    if (category == "strings")                          return kind == "ensemble" ? twoChords() : melody();
    if (category == "vocal")                            return kind == "choir" ? twoChords() : melody();
    if (category == "texture")                          return drone();
    if (category == "film")                             return kind == "hit" ? oneNote (29, 2) : bassLine();
    if (category == "notes")                            return kind == "chord" ? melody() : kind == "scale" ? everyKey() : heldChords();
    if (category == "drum" && kind == "kit")            return beat();
    if (category == "fx" && kind == "impact")           return hits (29);
    if (category == "fx" && kind != "zap")              return oneNote (60, 3.8);
    return hits (60);
}
}

Phrase phraseFor (const Preset& p)
{
    // An 808 that nobody sorted is still a bass, and anything else is most likely to be hit.
    auto phrase = phraseOf (p.category.empty() && p.device == "bass808" ? "bass" : presets::categoryOf (p), presets::kindOf (p));

    if (const auto start = notation::parsePitch (p.note); start && ! phrase.notes.empty())
    {
        const float shift = (float) *start - phrase.notes.front().pitch;
        for (auto& n : phrase.notes) n.pitch += shift;
    }

    return phrase;
}

std::vector<std::string> problemsOf (const Preset& p)
{
    std::vector<std::string> problems;
    const auto check = [&] (const Status& s)            { if (! s) problems.push_back (s.error().message); };
    check (presets::checkWords (p));
    if (! p.note.empty() && ! notation::parsePitch (p.note)) problems.push_back ("'" + p.note + "' is not a note");

    std::map<std::string, std::unique_ptr<dsp::Processor>> devices;
    std::map<std::string, const presets::Settings*> settings;
    const auto names = p.deviceNames();
    bool onlyNoteEffects = true;

    for (std::size_t i = 0; i < names.size(); ++i)
    {
        auto device = devices::findType (i == 0 ? p.device : p.following[i - 1].type)->create();
        if (device->isInstrument() && ! onlyNoteEffects) problems.push_back (names[i] + " is an instrument behind another device");
        if (device->changesNotes() && ! onlyNoteEffects) problems.push_back (names[i] + " is a note effect behind another device");
        onlyNoteEffects = onlyNoteEffects && device->changesNotes();
        settings[names[i]] = i == 0 ? &p.settings : &p.following[i - 1].settings;
        std::set<std::string> seen;

        for (auto& [setting, value] : *settings[names[i]])
        {
            const auto index = indexOf (*device, setting);
            if (! seen.insert (setting).second)                                 problems.push_back (names[i] + "." + setting + " is there twice");
            if (! index && setting == "sample")                                 continue;

            if (const auto text = textOf (*device, setting))
            {
                // Whether a sound pack is there says nothing about the preset.
                if (device->data()[*text].kind == dsp::DataInfo::Kind::installed) continue;
                if (const auto data = prepared (*device, *text, value); ! data) problems.push_back (names[i] + "." + data.error().message);
                continue;
            }

            if (! index)                                                        problems.push_back (names[i] + " has no " + setting);
            else if (auto v = valueOf (device->parameters()[*index], value); ! v) problems.push_back (names[i] + "." + v.error().message);
        }

        devices[names[i]] = std::move (device);
    }

    std::map<std::string, std::span<const dsp::ParameterInfo>> tables;
    for (auto& [name, device] : devices) tables[name] = device->parameters();
    for (auto& macro : p.macros) tables["macro" + std::to_string (macro.number)] = modulation::infoFor (modulation::Type::macro).parameters;
    for (auto& m : p.modulators)
    {
        tables[m.name] = modulation::findType (m.type)->parameters;
        settings[m.name] = &m.settings;
    }

    /** Null, after noting it, if it isn't there or stands still. */
    const auto moved = [&] (const std::string& part, const std::string& setting, const std::string& what) -> const dsp::ParameterInfo*
    {
        const auto& table = tables.at (part);
        const auto info = std::ranges::find (table, setting == "active" ? devices::bypassId : std::string_view (setting), &dsp::ParameterInfo::id);
        if (info == table.end()) problems.push_back (what + ", which doesn't exist");
        else if (! info->automatable) problems.push_back (what + ", which can't be moved");
        return info != table.end() && info->automatable ? &*info : nullptr;
    };

    for (auto& m : p.modulators)
        for (auto& [setting, value] : m.settings)
        {
            if (setting == "name") continue;
            if (setting == "curve")  { if (const auto cycle = modulation::parseCycle (value); ! cycle) problems.push_back (m.name + "." + cycle.error().message); continue; }
            if (setting == "values") { if (const auto steps = modulation::parseSteps (value); ! steps) problems.push_back (m.name + "." + steps.error().message); continue; }

            if (setting == "route")
            {
                const auto target = juce::String::fromUTF8 (value.c_str()).upToFirstOccurrenceOf (" ", false, false);
                const auto part = target.upToFirstOccurrenceOf (".", false, false).toStdString();
                moved (part, target.fromFirstOccurrenceOf (".", false, false).toStdString(), m.name + " moves " + target.toStdString());
                continue;
            }

            const auto& table = tables.at (m.name);
            const auto info = std::ranges::find (table, setting, &dsp::ParameterInfo::id);
            if (info == table.end())                         problems.push_back (m.name + " has no " + setting);
            else if (auto v = valueOf (*info, value); ! v)   problems.push_back (m.name + "." + v.error().message);
        }

    for (auto& macro : p.macros)
        for (auto& t : macro.targets)
        {
            const auto what = macro.name + " moves " + t.device + "." + t.setting;
            const auto* found = moved (t.device, t.setting, what);
            if (found == nullptr) continue;
            const auto& info = *found;
            if (const auto curve = parseNumber (t.curve.empty() ? "0" : t.curve, Unit::none); ! curve || std::abs (*curve) > 1) problems.push_back (what + " with a wrong curve");
            const auto from = valueOf (info, t.from), to = valueOf (info, t.to);
            if (! info.choices.empty() || ! from || ! to || *from == *to) { problems.push_back (what + " over a wrong range"); continue; }

            // The macro starts where the preset is, so that has to lie on its way.
            float now = info.defaultValue;
            for (auto& [setting, value] : *settings.at (t.device))
                if (const auto v = setting == t.setting ? valueOf (info, value) : Result<float> (now); v) now = *v;
            if (now < std::min (*from, *to) || now > std::max (*from, *to)) problems.push_back (what + ", which starts outside the range");
        }

    return problems;
}

bool playsNotes (const Preset& p)
{
    return factsOf (p.device).isInstrument || std::ranges::any_of (p.following, [] (auto& d) { return factsOf (d.type).isInstrument; });
}

bool isForNotes (const Preset& p)
{
    return factsOf (p.device).changesNotes && std::ranges::all_of (p.following, [] (auto& d) { return factsOf (d.type).changesNotes; });
}

std::string missingSound (const Preset& p)
{
    const auto check = [] (const std::string& type, const presets::Settings& settings) -> std::string
    {
        const auto& soundSetting = factsOf (type).soundSetting;
        for (auto& [setting, value] : settings)
            if (setting == soundSetting)
                if (const auto sound = sampled::findSound (value); ! sound) return sound.error().message;
        return {};
    };

    auto missing = check (p.device, p.settings);
    for (auto& d : p.following) if (missing.empty()) missing = check (d.type, d.settings);
    return missing;
}

//==============================================================================
Result<PresetSound> PresetSound::create (const Preset& p)
{
    PresetSound sound;
    sound.names = p.deviceNames();

    for (std::size_t i = 0; i < sound.names.size(); ++i)
    {
        auto device = devices::findType (i == 0 ? p.device : p.following[i - 1].type)->create();
        for (std::size_t k = 0; k < device->parameters().size(); ++k) device->setParameter (k, device->parameters()[k].defaultValue);
        for (std::size_t k = 0; k < device->data().size(); ++k) device->setData (k, device->prepareData (k, {}).data);
        sound.devices.push_back (std::move (device));

        for (auto& [setting, value] : i == 0 ? p.settings : p.following[i - 1].settings)
            if (setting != "sample")
                if (auto status = sound.set (sound.names[i], setting, value); ! status) return status.error();

        sound.devices.back()->prepare ({ sampleRate, blockSize, true });
        sound.numNoteEffects += sound.devices.back()->changesNotes() ? 1 : 0;
        sound.hasInstrument = sound.hasInstrument || sound.devices.back()->isInstrument();
    }

    if (sound.numNoteEffects == sound.devices.size())
    {
        static const auto plain = presets::parse ("Plain", "device = wavetable\nosc1.position = 66.7%\nenv1.decay = 0.4s\nenv1.sustain = -12dB\nenv1.release = 0.08s\nlevel = -12dB");
        auto synth = create (*plain);
        if (! synth) return synth.error();
        sound.devices.push_back (std::move (synth->devices.front()));
    }

    return sound;
}

Status PresetSound::set (const std::string& name, const std::string& setting, const std::string& text)
{
    const auto place = std::find (names.begin(), names.end(), name);
    if (place == names.end()) return Error { "the preset has no " + name };
    auto& device = *devices[(std::size_t) (place - names.begin())];

    if (const auto index = textOf (device, setting))
    {
        auto data = prepared (device, *index, text);
        if (! data) return data.error();
        device.setData (*index, std::move (*data));
        return Ok {};
    }

    const auto index = indexOf (device, setting);
    if (! index) return Error { name + " has no " + setting };
    const auto value = valueOf (device.parameters()[*index], text);
    if (! value) return value.error();
    device.setParameter (*index, *value);
    return Ok {};
}

double PresetSound::tailSeconds() const
{
    double seconds = 0;
    for (auto& d : devices) seconds += d->tailSeconds();
    return seconds;
}

int PresetSound::latencySamples() const
{
    int samples = 0;
    for (auto& d : devices) samples += d->latencySamples();
    return samples;
}

namespace
{
std::vector<dsp::NoteEvent> eventsOf (const Phrase& phrase)
{
    constexpr double sampleRate = PresetSound::sampleRate;
    std::vector<dsp::NoteEvent> events;
    std::int32_t id = 0;

    for (auto& n : phrase.notes)
    {
        dsp::NoteEvent on;
        on.sampleOffset = (int) (n.start * sampleRate);
        on.noteId = ++id;
        on.pitch = n.pitch;
        on.velocity = n.velocity;
        auto off = on;
        off.type = dsp::NoteEvent::Type::off;
        off.sampleOffset = (int) ((n.start + n.length) * sampleRate);
        events.insert (events.end(), { on, off });
    }

    // A note that ends where another begins ends first, unless they overlap on purpose.
    std::stable_sort (events.begin(), events.end(), [] (auto& a, auto& b)
        { return a.sampleOffset != b.sampleOffset ? a.sampleOffset < b.sampleOffset : a.type > b.type; });
    return events;
}
}

std::vector<dsp::NoteEvent> PresetSound::notesOf (const Phrase& phrase)
{
    std::vector<dsp::Processor*> effects;
    for (auto& d : std::span (devices).first (numNoteEffects)) effects.push_back (d.get());
    for (auto* e : effects) e->reset();
    return runNoteEffects (effects, eventsOf (phrase), { sampleRate, blockSize, true }, { .isPlaying = true }, (int) (phrase.seconds * sampleRate));
}

StereoAudio PresetSound::play (const Phrase& phrase, bool withEffects)
{
    const auto length = (std::size_t) (phrase.seconds * sampleRate);
    StereoAudio audio { std::vector<float> (length), std::vector<float> (length) };
    run (audio, numNoteEffects > 0 ? notesOf (phrase) : eventsOf (phrase), withEffects ? devices.size() : numNoteEffects + 1);
    return audio;
}

StereoAudio PresetSound::process (StereoAudio audio)
{
    run (audio, {}, devices.size());
    return audio;
}

void PresetSound::run (StereoAudio& audio, std::span<const dsp::NoteEvent> events, std::size_t numDevices)
{
    for (auto& d : devices) d->reset();
    std::vector<dsp::NoteEvent> here;
    const auto began = std::clock();

    for (std::size_t start = 0; start < audio.left.size(); start += blockSize)
    {
        const int n = (int) std::min<std::size_t> (blockSize, audio.left.size() - start);
        here.clear();
        for (; ! events.empty() && events.front().sampleOffset < (int) start + n; events = events.subspan (1))
        {
            here.push_back (events.front());
            here.back().sampleOffset -= (int) start;
        }

        dsp::Block block { audio.left.data() + start, audio.right.data() + start, n };
        block.transport = { 120, (double) start / sampleRate * 2.0, true };

        for (std::size_t i = numNoteEffects; i < numDevices; ++i)
        {
            block.events = i == numNoteEffects || devices[i]->takesNotes() ? std::span<const dsp::NoteEvent> (here) : std::span<const dsp::NoteEvent>();
            devices[i]->process (block);
        }

        if (onBlock && ! onBlock (audio, start, (std::size_t) n)) return;
    }

    lastCost = (double) (std::clock() - began) / CLOCKS_PER_SEC / ((double) audio.left.size() / sampleRate);
}
}
