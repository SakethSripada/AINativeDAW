#include "SoundUse.h"
#include "base/Text.h"
#include "commands/AudioCommands.h"
#include "commands/DeviceCommands.h"
#include "commands/PatternCommands.h"
#include "commands/PresetCommands.h"
#include "commands/PresetModulation.h"
#include "commands/Properties.h"
#include "commands/SoundKeys.h"
#include "commands/TrackCommands.h"
#include "devices/DevicePlugin.h"
#include "devices/SampleLoader.h"
#include "library/Catalog.h"
#include "library/KeptSounds.h"
#include "library/PresetFacts.h"
#include "library/SoundKinds.h"
#include "library/TrackPalette.h"
#include "plugins/PluginLibrary.h"

namespace daw::commands
{
namespace
{
using library::Catalog;
using library::SoundEntry;

juce::String toJuce (const std::string& text)           { return juce::String::fromUTF8 (text.c_str()); }

/** A sound of the catalog, or a sample from anywhere. */
struct Chosen : SoundEntry
{
    juce::File sample;
};

Result<Chosen> chosenSample (const Transaction& t, const std::string& path)
{
    const auto file = readFilePath (t, path);
    if (! file) return file.error();
    if (auto status = devices::checkSampleFile (*file); ! status) return status.error();

    auto place = library::placeOfSample (*file);
    Chosen sound;
    sound.type = place.kind == "drums" ? SoundEntry::Type::drum : SoundEntry::Type::instrument;
    sound.name = file->getFileNameWithoutExtension().toStdString();
    sound.kind = std::move (place.kind);
    sound.second = std::move (place.second);
    sound.track = std::move (place.track);
    sound.sample = *file;
    return sound;
}

/** A sound that a track can play now. */
Result<Chosen> playableSound (const Transaction& t, const std::string& name)
{
    if (juce::File::isAbsolutePath (toJuce (name))) return chosenSample (t, name);
    const auto sound = Catalog::get().choose (name);
    if (! sound) return sound.error();

    if (sound->kind == library::effectKind)
    {
        const auto preset = Catalog::get().presetOf (sound->id);
        const bool isBare = ! preset || sound->id == preset->device;
        return Error { "'" + sound->name + "' changes a sound and doesn't make one; use device.add(t1, '" + (preset ? preset->device : sound->name) + "'" + (isBare ? "" : ", preset='" + sound->name + "'") + ")" };
    }

    if (const auto preset = Catalog::get().presetOf (sound->id))
        if (const auto missing = presets::missingSound (*preset); ! missing.empty()) return Error { "'" + sound->name + "' can't be used: " + missing };
    return Chosen { *sound, {} };
}

Result<DeviceTypeId> deviceFor (const Transaction& t, const Chosen& sound)
{
    if (sound.sample != juce::File()) return DeviceTypeId { "sampler", {} };
    if (sound.type != SoundEntry::Type::plugin) return DeviceTypeId { Catalog::get().presetOf (sound.id)->device };
    for (auto& d : plugins::PluginLibrary::of (t.project.edit().engine).inEveryFormat()) if (d.createIdentifierString() == toJuce (sound.id)) return DeviceTypeId { {}, d };
    return Error { sound.name + " isn't installed any more" };
}

/** The whole sample, which sounds as it is where the track's hits are. */
Status giveSample (Transaction& t, DeviceRef device, const te::Track& track, const juce::File& sample)
{
    const std::pair<const char*, std::string> settings[] { { "sample", sample.getFullPathName().toStdString() }, { "root", std::to_string (Project::rootPitch (track)) }, { "start", "0" }, { "end", "100" } };

    for (auto& [name, value] : settings)
    {
        const auto property = findProperty (t.project, device, name);
        if (! property) return property.error();
        if (auto status = setProperty (t, device, *property, value); ! status) return status;
    }

    return Ok {};
}

/** Puts a sound in the place of an instrument and of all that came with that. Returns the new instrument. */
Result<DeviceRef> play (Transaction& t, TrackRef track, const Chosen& sound, te::Plugin* old, std::optional<int> place)
{
    const auto type = deviceFor (t, sound);
    if (! type) return type.error();
    std::optional<DeviceRef> kept;

    if (old != nullptr)
    {
        const auto* builtIn = dynamic_cast<const devices::DevicePlugin*> (old);
        const DeviceRef ref { Project::numberOf (old->state) };
        const DeviceChain chain { track, devicesOfPreset (t.project, ref) };

        // An instrument of the same kind stays, with what was automated and set around it.
        if (chain.devices.front().number == ref.number && builtIn != nullptr && builtIn->type() != nullptr && builtIn->type()->id == type->id) kept = ref;
        else
        {
            if (place) place = t.project.deviceListOf (track)->indexOf (t.project.device (chain.devices.front().number));
            removeModulation (t, chain);
            if (auto done = DeviceDelete::run (t, { chain.devices }); ! done) return done.error();
        }
    }

    if (! kept)
    {
        const auto added = addDevice (t, { { track }, *type, {}, {} }, place);
        if (! added) return added.error();
        kept = *added;
    }

    if (sound.sample != juce::File())
    {
        if (auto status = giveSample (t, *kept, *t.project.track (track.number), sound.sample); ! status) return status.error();
        return *kept;
    }

    if (type->plugin)
    {
        rememberSound (t, *t.project.device (kept->number), { sound.id, sound.name, sound.kind, sound.second });
        return *kept;
    }

    if (auto status = loadPreset (t, *kept, *Catalog::get().presetOf (sound.id), sound.id); ! status) return status.error();
    if (! sound.canHear && ! soundOf (t.project, *t.project.device (kept->number)).id.empty()) t.notice ("'" + sound.name + "' is silent for now: " + sound.whyNot);
    for (auto device : devicesOfPreset (t.project, *kept)) if (t.project.device (device.number)->isSynth()) return device;
    return *kept;
}

/** "Piano", or "Piano 2" if there is one. */
std::string unusedName (const Project& p, const std::string& name)
{
    std::set<std::string> taken;
    for (auto* track : p.tracks()) taken.insert (track->getName().toStdString());
    if (! taken.contains (name)) return name;
    int number = 2;
    while (taken.contains (name + " " + std::to_string (number))) ++number;
    return name + " " + std::to_string (number);
}

std::uint32_t colorOf (const te::Track& track)
{
    const auto color = track.getColour();
    return color.isTransparent() ? library::defaultTrackColor (Project::numberOf (track.state)) : color.getARGB();
}

/** The color for a track that was just put in its place. */
std::uint32_t colorFor (const Project& p, const te::Track& track, const std::string& kind)
{
    // The drums of a group belong together, and look it.
    if (const auto* group = track.getParentTrack(); group != nullptr && kind == "drums") return colorOf (*group);

    std::vector<std::uint32_t> beside, all;
    const auto tracks = p.tracks();
    for (std::size_t i = 0; i < tracks.size(); ++i)
    {
        if (tracks[i] == &track) continue;
        all.push_back (colorOf (*tracks[i]));
        if ((i > 0 && tracks[i - 1] == &track) || (i + 1 < tracks.size() && tracks[i + 1] == &track)) beside.push_back (all.back());
    }

    return library::colorForSound (kind, beside, all);
}

/** What plays recordings or what others send to it would sound different with an instrument and its effects in it. */
Status checkPlaysNotes (const Project& p, const te::Track& track, const std::string& sound)
{
    const auto ref = Ref { Kind::track, Project::numberOf (track.state) }.toString();
    const auto instead = "; sound.add(" + quoteText (sound) + ") makes a track for it";
    if (Project::isGroup (track)) return Error { ref + " is a group; choose the sound of each of its tracks" };

    switch (kindOf (p, track))
    {
        case TrackKind::audio:      return Error { ref + " holds audio, which an instrument doesn't play" + instead };
        case TrackKind::returns:    return Error { ref + " only plays what is sent to it" + instead };
        default:                    return Ok {};
    }
}
}

Result<TrackRef> SoundAdd::run (Transaction& t, const Args& a)
{
    const auto sound = playableSound (t, a.sound);
    if (! sound) return sound.error();

    // Below a track means below the whole group that it is in, unless the group is meant.
    auto after = a.after;
    if (after && ! a.in)
        for (auto* track = t.project.track (after->number); track != nullptr; track = track->getParentTrack()) after = TrackRef { Project::numberOf (track->state) };

    if (after && a.in)
        if (const auto* track = t.project.track (after->number); track != nullptr && track->getParentTrack() != t.project.track (a.in->number))
            return Error { Ref (*after).toString() + " is not in " + Ref (*a.in).toString() };

    const auto added = TrackAdd::run (t, { a.name.value_or (unusedName (t.project, sound->track)), a.in, after });
    if (! added) return added;
    auto& track = *t.project.track (added->number);
    if (! a.name) track.state.setProperty (ids::namedBySound, true, &t.project.undo());
    track.setColour (juce::Colour (colorFor (t.project, track, sound->kind)));
    setRoot (t, track, sound->root);

    if (const auto instrument = play (t, *added, *sound, nullptr, {}); ! instrument) return instrument.error();
    return added;
}

Result<DeviceRef> SoundUse::run (Transaction& t, const Args& a)
{
    const auto sound = playableSound (t, a.sound);
    if (! sound) return sound.error();
    const Ref ref (a.on);
    auto* track = t.project.track (a.on.number);
    if (track == nullptr) return Error { "there is no " + ref.toString() };
    if (auto status = checkPlaysNotes (t.project, *track, a.sound); ! status) return status.error();

    // The sound takes the place of one instrument. Others were added to play along with it.
    auto instruments = t.project.devicesOn (ref);
    std::erase_if (instruments, [] (auto* d) { return ! d->isSynth(); });
    auto* old = instruments.empty() ? nullptr : instruments.front();
    const auto refOf = [] (const te::Plugin* d) { return Ref { Kind::device, Project::numberOf (d->state) }; };

    if (a.instead)
    {
        const auto chosen = std::ranges::find (instruments, Ref (*a.instead), refOf);
        if (chosen == instruments.end()) return Error { Ref (*a.instead).toString() + " is not an instrument on " + ref.toString() };
        old = *chosen;
    }

    std::string others;
    for (auto* d : instruments) if (d != old) others += (others.empty() ? "" : ", ") + refOf (d).toString();
    if (! others.empty()) t.notice (ref.toString() + " still plays " + others + " too");

    // The first instrument says what the track is, and where its notes are written.
    const bool isMain = instruments.empty() || old == instruments.front(), isAlone = others.empty();
    const auto before = soundOf (t.project, *track);
    if (isMain && hitsOf (t.project, *track) == Hits::none) setRoot (t, *track, sound->root);
    const auto instrument = play (t, a.on, *sound, old, isAlone ? std::optional<int>() : 0);
    if (! instrument) return instrument;

    // What several play together is up to whoever put them there.
    if (isAlone)
    {
        auto& device = *t.project.device (instrument->number);
        moveHits (t, *track, before, *sound, device);
        noticeUnheard (t, *track, *sound, device);
    }

    if (! isMain) return instrument;
    const auto name = t.project.nameOf (ref);
    if (track->state[ids::namedBySound] && name != sound->track && ! name.starts_with (sound->track + " "))
    {
        const auto now = unusedName (t.project, sound->track);
        track->setName (toJuce (now));
        t.changed (ref, "name", name, now);
        renamePatternsWith (t, *track, name, now);
        t.notice (ref.toString() + " is now called '" + now + "', after its sound; before it was '" + name + "'");
    }

    return instrument;
}

Result<Ok> SoundFavorite::run (Transaction& t, const Args& a)
{
    if (library::KeptSounds::ofUser() == nullptr) return Error { "the user's favorites are kept by the application, which isn't what runs here" };
    auto id = a.sound;

    if (juce::File::isAbsolutePath (toJuce (a.sound)))
    {
        const auto file = readFilePath (t, a.sound);
        if (! file) return file.error();
        if (a.on && ! file->existsAsFile()) return Error { "there is no file " + a.sound };
        id = file->getFullPathName().toStdString();
    }
    else
    {
        const auto sound = Catalog::get().choose (a.sound);
        if (! sound) return sound.error();
        id = sound->id;
    }

    t.whenDone ([id, on = a.on]() -> Status
    {
        if (auto* kept = library::KeptSounds::ofUser()) kept->setFavorite (id, on);
        return Ok {};
    });
    return Ok {};
}

//==============================================================================
namespace
{
constexpr std::string_view favoritesKind = "favorites";

/** One line. By the name wherever that is enough to get it. */
std::string lineOf (const SoundEntry& e)
{
    const auto named = Catalog::get().choose (e.name);
    auto text = quoteText (named && named->id == e.id ? e.name : e.id) + " " + e.kind + (e.second.empty() ? "" : ", " + e.second);
    std::string more;
    for (auto& word : e.words) more += (more.empty() ? ": " : " ") + word;
    return text + more + (e.type == SoundEntry::Type::plugin ? " (plugin)" : e.canHear ? "" : " (" + e.whyNot + ")") + (e.isRough ? " (less polished)" : "") + (e.isFavorite ? " (favorite)" : "");
}

/** In the order in which they were marked. */
std::string listFavorites (const std::string& words, const std::function<bool (const juce::File&)>& mayUseFile)
{
    const auto* kept = library::KeptSounds::ofUser();
    const auto wanted = juce::StringArray::fromTokens (toJuce (words), " ", {});
    std::string text;

    for (auto& id : kept != nullptr ? kept->favorites() : std::vector<std::string>())
    {
        std::string line;
        if (const auto e = Catalog::get().find (id)) line = lineOf (*e);
        else if (juce::File::isAbsolutePath (toJuce (id)) && (! mayUseFile || mayUseFile (juce::File (toJuce (id))))) line = quoteText (id) + " file";
        const auto shown = toJuce (line);
        if (! line.empty() && std::ranges::all_of (wanted, [&] (auto& w) { return shown.containsIgnoreCase (w); })) text += (text.empty() ? "" : "\n") + line;
    }

    return text.empty() ? "no favorites" + std::string (words.empty() ? "; sound.favorite('name') marks one" : " have these words") : text;
}
}

Result<std::string> listCatalog (std::string_view query, const std::function<bool (const juce::File&)>& mayUseFile)
{
    constexpr std::size_t pageLength = 30;
    std::string words, kind;
    std::size_t page = 1;

    // The quotes are the ones of sounds('warm piano', kind=keys).
    for (auto& part : juce::StringArray::fromTokens (juce::String::fromUTF8 (query.data(), (int) query.size()), " ,'\"", {}))
    {
        if (part.startsWith ("page="))      page = (std::size_t) juce::jlimit (1, 1000, part.substring (5).getIntValue());
        else if (part.startsWith ("kind=")) kind = part.substring (5).toLowerCase().toStdString();
        else if (part.isNotEmpty())         words += (words.empty() ? "" : " ") + part.toStdString();
    }

    if (kind == favoritesKind) return listFavorites (words, mayUseFile);
    if (! kind.empty() && std::ranges::count (library::soundKinds(), kind, &library::SoundKind::id) == 0)
        return Error { "there is no kind '" + kind + "'; those are " + Catalog::kindNames() + ", and favorites" };

    auto& catalog = Catalog::get();
    auto found = catalog.search (words, kind);
    const bool isExact = ! found.empty();
    if (! isExact) found = catalog.closest (words, kind);
    if (found.empty()) return std::string ("no sound has these words");

    const auto numPages = (found.size() + pageLength - 1) / pageLength;
    page = std::min (page, numPages);
    std::string text = isExact ? "" : "no sound has all of these words; closest:";

    for (auto i = (page - 1) * pageLength; i < std::min (found.size(), page * pageLength); ++i)
        text += (text.empty() ? "" : "\n") + lineOf (found[i]);

    if (numPages == 1) return text;
    return text + "\n" + std::to_string (found.size()) + " sounds, page " + std::to_string (page) + " of " + std::to_string (numPages)
             + (page < numPages ? "; sounds('" + words + "'" + (kind.empty() ? "" : ", kind=" + kind) + ", page=" + std::to_string (page + 1) + ") has more" : "");
}

void addSoundUseCommands (Registry& r)
{
    r.add<SoundAdd>();
    r.add<SoundUse>();
    r.add<SoundFavorite>();
}
}
