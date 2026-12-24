#include "Query.h"
#include "base/OldNames.h"
#include "base/Text.h"
#include "commands/AudioCommands.h"
#include "commands/AutomationCommands.h"
#include "commands/ControllerCommands.h"
#include "commands/DeviceCommands.h"
#include "commands/DrumLanes.h"
#include "commands/PluginCommands.h"
#include "commands/PluginLibraryCommands.h"
#include "commands/ModulationCommands.h"
#include "commands/PatternCommands.h"
#include "commands/PresetCommands.h"
#include "commands/Properties.h"
#include "commands/ReadyPatternCommands.h"
#include "commands/SongCommands.h"
#include "commands/SendCommands.h"
#include "commands/Silence.h"
#include "commands/Selection.h"
#include "commands/SoundQueryText.h"
#include "commands/SoundUse.h"
#include "commands/TrackSound.h"
#include "commands/WarpCommands.h"
#include "library/Catalog.h"
#include "library/Presets.h"
#include "model/ClipTakes.h"
#include "model/Patterns.h"
#include "model/Sections.h"
#include "model/SongLoop.h"

namespace daw::commands
{
namespace
{
std::string value (const Project& p, Ref ref, std::string_view property)
{
    return Registry::get().findProperty (ref.kind, property)->get (p, ref);
}

int noteCount (const Project& p, const juce::ValueTree& pattern)
{
    int count = 0;
    for (auto& [channel, notes] : patterns::notesIn (p, pattern)) count += (int) notes.size();
    return count;
}

std::string automatedNames (const Project& p, Ref ref)
{
    std::string text;
    for (auto& property : automatedProperties (p, ref)) text += (text.empty() ? " automated=" : ",") + quoteUnlessWord (property.name);
    return text;
}

std::string place (const Project& p, notation::Ticks ticks)     { return notation::printPosition (p.toPosition (ticks)); }

/** Everything about a track that differs from a new one, on one line. */
std::string trackLine (const Project& p, const te::Track& track, const std::map<int, Silence>& silent)
{
    const Ref ref { Kind::track, Project::numberOf (track.state) };
    std::string text = ref.toString() + " " + quoteText (p.nameOf (ref));
    if (Project::isGroup (track)) text += " group";
    if (auto* parent = track.getParentTrack()) text += " in=" + Ref { Kind::track, Project::numberOf (parent->state) }.toString();
    if (const auto kind = kindOf (p, track); kind != TrackKind::group) text += " kind=" + std::string (nameOf (kind));
    if (const auto sound = soundOf (p, track)) text += " sound=" + quoteText (sound->name);
    text += " vol=" + value (p, ref, "vol");
    if (const auto pan = value (p, ref, "pan"); pan != "0") text += " pan=" + pan;
    if (value (p, ref, "mute") == "on") text += " mute";
    if (value (p, ref, "solo") == "on") text += " solo";
    if (Project::rootPitch (track) != 60) text += " root=" + value (p, ref, "root");
    if (! Project::isGroup (track))
        if (const auto swing = value (p, ref, "swing"); swing != "100%") text += " swing=" + swing;
    if (const auto choke = value (p, ref, "choke"); choke != "none") text += " choke=" + choke;
    if (const auto output = value (p, ref, "output"); output != "none") text += " output=" + output;
    text += automatedNames (p, ref);

    std::string devices;
    for (auto* d : p.devicesOn (ref)) devices += (devices.empty() ? " | " : " > ") + Ref { Kind::device, Project::numberOf (d->state) }.toString() + " " + quoteUnlessWord (d->getName().toStdString()) + (isActive (p, { Kind::device, Project::numberOf (d->state) }) ? "" : " (off)");
    const auto sends = describeSends (p, ref);
    std::string modulators;
    for (auto* m : p.modulatorsOn (ref)) modulators += " " + Ref { Kind::modulator, Project::numberOf (m->state) }.toString() + " " + quoteUnlessWord (m->getName().toStdString());

    std::string silence;
    if (const auto found = silent.find (ref.number); found != silent.end())
        silence = " | silent: " + (found->second.cause == Silence::Cause::noInstrument ? std::string ("no instrument") : describe (p, found->second));

    return text + describeRoutesTo (p, ref) + devices + (sends.empty() ? "" : " | sends " + sends) + (modulators.empty() ? "" : " | modulators" + modulators) + silence;
}

/** The swing and groove of the song or a pattern, where they aren't the usual ones. */
std::string feelText (const Project& p, Ref ref, std::string_view usualSwing)
{
    std::string text;
    if (const auto swing = value (p, ref, "swing"); swing != usualSwing) text += " swing=" + swing;
    if (value (p, ref, "groove") != "none") text += " groove=own";
    return text;
}

std::string patternLine (const Project& p, const juce::ValueTree& pattern)
{
    const Ref ref { Kind::pattern, Project::numberOf (pattern) };
    auto* owner = patterns::ownerOf (p, pattern);
    return ref.toString() + " " + quoteText (p.nameOf (ref)) + (owner != nullptr ? " on=" + Ref { Kind::track, Project::numberOf (owner->state) }.toString() : "")
             + " len=" + value (p, ref, "len") + feelText (p, ref, "song") + " " + std::to_string (noteCount (p, pattern)) + "n clips="
             + std::to_string (patterns::placements (p, ref.number).size());
}

std::string clipLine (const Project& p, const patterns::Placement& c)
{
    return Ref { Kind::clip, c.number }.toString() + " " + place (p, c.start) + ".." + place (p, c.start + c.length) + " "
             + Ref { Kind::pattern, Project::numberOf (c.pattern) }.toString()
             + (c.offset != 0 ? " offset=" + notation::printTicks (c.offset) : "") + (c.mute ? " mute" : "");
}

std::string clipLine (const Project& p, const clips::Clip& c)
{
    const auto take = takes::choiceOf (p, c);
    return (c.audio != nullptr ? describeAudioClip (p, { Kind::clip, c.number }) : clipLine (p, c.notes))
             + (take.count > 1 ? " take=" + std::to_string (take.chosen) + "/" + std::to_string (take.count) : "");
}

/** Where each take is and what it plays, for one with several. */
std::string takeLines (const Project& p, const clips::Clip& c)
{
    std::string text;
    if (takes::choiceOf (p, c).count == 1) return text;

    if (c.audio == nullptr)
    {
        for (int number : takes::patternsOf (p, c)) text += " " + Ref { Kind::pattern, number }.toString();
        return "\ntakes:" + text;
    }

    for (int number = 1; auto& take : takes::all (*c.audio))
        text += "\n  take " + std::to_string (number++) + " " + place (p, take.start) + ".." + place (p, take.end()) + " " + quoteText (take.clip[te::IDs::source].toString().toStdString());

    return text;
}

/** Note clips are listed with their patterns instead. */
std::string audioClipLines (const Project& p, const te::Track* onlyOn = nullptr)
{
    std::string text;
    for (auto& c : clips::all (p))
        if (c.audio != nullptr && (onlyOn == nullptr || c.audio->getTrack() == onlyOn)) text += "\n" + clipLine (p, c);

    return text;
}

std::string sectionsLine (const Project& p)
{
    std::string text;

    for (auto& s : sections::all (p))
        text += (text.empty() ? "sections: " : ", ") + Ref { Kind::section, s.number }.toString() + " " + quoteText (s.name) + " " + place (p, s.start) + ".." + place (p, s.end);

    return text;
}

Result<std::string> notesText (const Project& p, const juce::ValueTree& pattern, const std::optional<BarRange>& bars)
{
    auto notes = patterns::notesIn (p, pattern);

    if (bars)
    {
        const auto bar = patterns::ticksPerBar (p, pattern), from = (bars->first - 1) * bar, to = (bars->end - 1) * bar;

        for (auto& [channel, list] : notes)
        {
            std::erase_if (list, [&] (auto& n) { return n.start < from || n.start >= to; });
            for (auto& n : list) n.start -= from;
        }
    }

    std::erase_if (notes, [] (auto& lane) { return lane.second.empty(); });
    if (notes.empty()) return std::string ("-");
    const auto lanes = lanesFor (p, pattern);
    return notation::printNotes (notes, notesContext (p, pattern, lanes));
}

std::string songText (const Session& session)
{
    auto& p = session.project();
    const Ref song { Kind::song };
    std::string text = quoteText (p.nameOf (song)) + " " + value (p, song, "tempo") + " " + value (p, song, "meter");
    if (const auto key = value (p, song, "key"); ! key.empty()) text += " " + quoteUnlessWord (key);
    text += feelText (p, song, "0%");
    if (value (p, song, "swingStep") != "1/16") text += " swingStep=" + value (p, song, "swingStep");

    notation::Ticks end = 0;
    for (auto& c : clips::all (p)) end = std::max (end, c.end());
    text += end > 0 ? " ends " + place (p, end) : " empty";

    text += " loop=" + songloop::describe (p);

    if (const auto changes = describeSongTime (p); ! changes.empty()) text += "\n" + changes;
    if (const auto sections = sectionsLine (p); ! sections.empty()) text += "\n" + sections;
    const auto silent = silentTracks (p);
    for (auto* track : p.tracks()) text += "\n" + trackLine (p, *track, silent);
    text += "\nmaster vol=" + value (p, { Kind::master }, "vol");
    for (auto& pattern : patterns::all (p)) text += "\n" + patternLine (p, pattern);
    return text + audioClipLines (p);
}

std::string describe (const Session& session, Ref ref)
{
    auto& p = session.project();

    switch (ref.kind)
    {
        case Kind::song:
            return songText (session);

        case Kind::track:
        {
            auto& track = *p.track (ref.number);
            auto text = trackLine (p, track, silentTracks (p));

            for (auto& pattern : patterns::all (p))
                if (patterns::ownerOf (p, pattern) == &track)
                {
                    text += "\n" + patternLine (p, pattern);
                    for (auto& c : patterns::placements (p, Project::numberOf (pattern))) text += "\n  " + clipLine (p, clips::find (p, c.number));
                }

            for (auto* m : p.modulatorsOn (ref)) text += "\n" + describe (session, { Kind::modulator, Project::numberOf (m->state) });
            return text + audioClipLines (p, &track);
        }

        case Kind::pattern:
        {
            const auto pattern = patterns::find (p, ref.number);
            auto text = patternLine (p, pattern);
            for (auto& c : patterns::placements (p, ref.number)) text += "\n  " + clipLine (p, clips::find (p, c.number));
            return text + "\n" + *notesText (p, pattern, {});
        }

        case Kind::clip:
        {
            const auto clip = clips::find (p, ref.number);
            if (clip.audio != nullptr) return clipLine (p, clip) + " file=" + quoteText (audioclips::fileOf (*clip.audio).getFullPathName().toStdString()) + takeLines (p, clip);
            return clipLine (p, clip) + takeLines (p, clip) + "\n" + patternLine (p, clip.notes.pattern) + "\n" + *notesText (p, clip.notes.pattern, {});
        }

        case Kind::section:
        {
            const auto section = *sections::find (p, ref.number);
            auto text = ref.toString() + " " + quoteText (section.name) + " " + place (p, section.start) + ".." + place (p, section.end);

            for (auto& c : patterns::placements (p))
                if (c.start < section.end && c.start + c.length > section.start) text += "\n" + clipLine (p, clips::find (p, c.number));

            return text;
        }

        case Kind::device:
            return describeDevice (p, ref) + automatedNames (p, ref) + describeRoutesTo (p, ref);

        case Kind::modulator:
            return describeModulator (p, ref) + automatedNames (p, ref) + describeRoutesTo (p, ref);

        case Kind::master:
        {
            auto text = "master vol=" + value (p, ref, "vol") + " pan=" + value (p, ref, "pan") + automatedNames (p, ref) + describeRoutesTo (p, ref);
            for (auto* d : p.devicesOn (ref)) text += "\n" + describe (session, { Kind::device, Project::numberOf (d->state) });
            for (auto* m : p.modulatorsOn (ref)) text += "\n" + describe (session, { Kind::modulator, Project::numberOf (m->state) });
            return text;
        }
    }

    return {};
}

std::string historyLine (const HistoryLog::Entry& e, bool isWhole)
{
    std::string text = "h" + std::to_string (e.number) + (e.revision > 0 ? " r" + std::to_string (e.revision) : "") + " "
                         + e.time.formatted ("%Y-%m-%d %H:%M").toStdString() + " " + e.author + " " + quoteText (e.label) + (e.isUndone ? " (undone)" : "");
    const auto shown = isWhole ? e.changes.size() : std::min<std::size_t> (e.changes.size(), 3);
    const int more = (int) (e.changes.size() - shown) + e.moreChanges;
    for (std::size_t i = 0; i < shown; ++i) text += (isWhole ? "\n  " : i == 0 ? ": " : "; ") + e.changes[i];
    if (more > 0) text += (isWhole ? "\n  and " : "; and ") + std::to_string (more) + " more";
    if (isWhole && ! e.script.empty()) text += "\nscript:\n" + e.script;
    return text;
}

/** Oldest first. The words are a number of entries, one entry such as h12, or text to look for. */
Result<std::string> historyText (const HistoryLog& log, const std::string& words)
{
    const auto isNumber = [] (std::string_view text) { return ! text.empty() && text.size() < 7 && text.find_first_not_of ("0123456789") == std::string_view::npos; };

    if (words.starts_with ('h') && isNumber (std::string_view (words).substr (1)))
    {
        const auto* entry = log.find (std::stoi (words.substr (1)));
        if (entry == nullptr) return Error { "there is no " + words + " in the history" };
        return historyLine (*entry, true);
    }

    const auto wanted = isNumber (words) ? (std::size_t) std::stoi (words) : (std::size_t) 20;
    const auto text = isNumber (words) ? juce::String() : juce::String (juce::CharPointer_UTF8 (words.c_str()));
    std::vector<const HistoryLog::Entry*> found;

    for (auto e = log.entries().rbegin(); e != log.entries().rend() && found.size() < wanted; ++e)
        if (text.isEmpty() || juce::String (juce::CharPointer_UTF8 ((e->author + " " + e->label).c_str())).containsIgnoreCase (text)) found.push_back (&*e);

    std::string lines;
    for (auto e = found.rbegin(); e != found.rend(); ++e) lines += (lines.empty() ? "" : "\n") + historyLine (**e, false);
    return lines.empty() ? "nothing in the history" : lines;
}

/** What comes before the bracket, and where that is. A name behind a dot can be quoted as in scripts: d2.'Mix (2)'.automation. */
std::pair<std::string, std::size_t> takeName (const std::string& item)
{
    std::string name;
    std::size_t i = 0;

    while (i < item.size() && item[i] != '(')
    {
        const auto end = name.ends_with ('.') && (item[i] == '\'' || item[i] == '"') ? item.find (item[i], i + 1) : std::string::npos;
        if (end == std::string::npos) { name += item[i++]; continue; }
        name += item.substr (i + 1, end - i - 1);
        i = end + 1;
    }

    return { name, i < item.size() ? i : std::string::npos };
}

Result<std::string> readItem (const Session& session, const std::string& item, const ReadOptions& options)
{
    auto& p = session.project();
    const auto taken = takeName (item);
    const auto& name = taken.first;
    const auto open = taken.second;
    const auto inside = open == std::string::npos ? std::string() : item.substr (open + 1, item.rfind (')') - open - 1);

    if (name == "sections")
    {
        const auto text = sectionsLine (p);
        return text.empty() ? "none" : text;
    }

    if (name == "tempo" || name == "meter") return describeSongTime (p, true);
    if (name == "knobs") return describeKnobs (p);

    if (name == "modulators")
    {
        std::string text;
        for (auto* m : p.modulators()) text += (text.empty() ? "" : "\n") + describe (session, { Kind::modulator, Project::numberOf (m->state) });
        return text.empty() ? "none" : text;
    }

    if (name == "tracks" || name == "patterns" || name == "clips" || name == "devices")
    {
        const auto refs = select (p, name, inside);
        if (! refs) return refs.error();
        const auto silent = name == "tracks" ? silentTracks (p) : std::map<int, Silence>();
        std::string text;

        for (auto ref : *refs)
        {
            text += text.empty() ? "" : "\n";
            if (ref.kind == Kind::track)        text += trackLine (p, *p.track (ref.number), silent);
            else if (ref.kind == Kind::pattern) text += patternLine (p, patterns::find (p, ref.number));
            else if (ref.kind == Kind::clip)    text += clipLine (p, clips::find (p, ref.number));
            else                                text += describe (session, ref);
        }

        return text.empty() ? "none" : text;
    }

    const auto words = juce::String (juce::CharPointer_UTF8 (inside.c_str())).unquoted().toStdString();
    if (name == "history") return historyText (session.log(), words);
    if (name == "plugins.blocked") return listBlockedPlugins (p.edit().engine);
    if (name == "plugins.scan") return describePluginScan (p.edit().engine);
    if (name == "plugins") return listInstalledPlugins (p.edit().engine, words);
    if (name == "presets") return listPresets (words);
    if (name == "sounds")  return listCatalog (inside, options.mayUseFile);
    if (name == "ready")   return listReadyPatterns (inside);
    if (name == "library") return options.sounds != nullptr ? listSounds (*options.sounds, inside, options.mayUseFile) : Error { "there is no library of sounds here" };
    if (const auto whole = p.find (name)) return describe (session, *whole);

    // Names may contain dots, and so may properties: "Kick 1.5".vol, d2.b1.freq.
    auto dot = name.find ('.');
    if (dot == std::string::npos) return p.find (name).error();
    auto ref = p.find (name.substr (0, dot));

    while (! ref && (dot = name.find ('.', dot + 1)) != std::string::npos)
        ref = p.find (name.substr (0, dot));

    if (! ref) return p.find (name.substr (0, name.find ('.'))).error();
    const auto property = name.substr (dot + 1);

    // A plugin's settings are named as they were asked for, "gain" for Gain, but an old name gives way to the new one.
    const auto shownName = [] (const PropertyInfo& info, const std::string& asked) { return info.name == currentName (asked) ? info.name : asked; };

    if (property == "notes" && (ref->kind == Kind::pattern || ref->kind == Kind::clip))
    {
        const auto pattern = ref->kind == Kind::pattern ? patterns::find (p, ref->number) : clips::find (p, ref->number).notes.pattern;
        if (! pattern.isValid()) return Error { ref->toString() + " is an audio clip, which has no notes" };
        std::optional<BarRange> bars;

        if (! inside.empty())
        {
            const auto text = inside.starts_with ("bars=") ? inside.substr (5) : inside;
            const auto range = ValueType<BarRange>::read ({ script::Expression::Type::word, text, {} }, { p, {} }, Unit::none);
            if (! range) return range.error();
            bars = *range;
        }

        return notesText (p, pattern, bars);
    }

    if (property == "params" && ref->kind == Kind::device)
    {
        if (const auto* plugin = dynamic_cast<const te::ExternalPlugin*> (p.device (ref->number))) return listPluginParameters (*plugin, words);
        return describeDevice (p, *ref);
    }

    if (property == "presets" && ref->kind == Kind::device)
        if (const auto* plugin = dynamic_cast<const te::ExternalPlugin*> (p.device (ref->number))) return listPluginPresets (*plugin, words);

    if (property == "automation")
    {
        const auto text = describeAutomation (p, *ref);
        return text.empty() ? ref->toString() + " has no automation" : text;
    }

    if (property == "analysis" && ref->kind == Kind::clip) return describeAnalysis (p, *ref);

    constexpr std::string_view suffix = ".automation";

    if (property.ends_with (suffix))
    {
        const auto asked = property.substr (0, property.size() - suffix.size());
        const auto info = findProperty (p, *ref, asked);
        if (! info) return info.error();
        const auto curve = notation::printCurve (curveOf (p, *ref, *info));
        return ref->toString() + "." + shownName (*info, asked) + std::string (suffix) + (curve.empty() ? " is empty" : " " + curve);
    }

    const auto info = findProperty (p, *ref, property);
    if (! info) return info.error();
    return ref->toString() + "." + shownName (*info, property) + "=" + quoteUnlessWord (info->get (p, *ref));
}

std::string stepText (const Step& step)
{
    std::string text = std::to_string (step.revision) + " " + step.author + " " + quoteText (step.label);
    const std::size_t shown = std::min<std::size_t> (step.changes.size(), 12);
    for (std::size_t i = 0; i < shown; ++i) text += (i == 0 ? ": " : "; ") + step.changes[i].toString();
    if (step.changes.size() > shown) text += "; and " + std::to_string (step.changes.size() - shown) + " more";
    return text;
}
}

Result<std::string> read (const Session& session, const std::string& query, const ReadOptions& options)
{
    std::string text = "r" + std::to_string (session.revision());

    if (options.since)
    {
        const auto steps = session.stepsSince (*options.since);
        if (steps.empty()) text += " nothing changed since r" + std::to_string (*options.since);
        else if (steps.front().revision > *options.since + 1) text += " (older changes are no longer listed; read the song again)";
        for (auto& step : steps) text += "\n" + stepText (step);
    }

    for (auto& item : juce::StringArray::fromTokens (juce::String (juce::CharPointer_UTF8 (query.c_str())), ";", "\"'"))
    {
        if (item.trim().isEmpty()) continue;
        const auto answer = readItem (session, item.trim().unquoted().toStdString(), options);
        if (! answer) return answer.error();
        text += "\n" + *answer;
    }

    if ((int) text.size() > options.maxCharacters)
    {
        const auto cut = text.rfind ('\n', (std::size_t) options.maxCharacters);
        const auto kept = cut == std::string::npos ? (std::size_t) options.maxCharacters : cut;
        const auto lines = std::count (text.begin() + (std::ptrdiff_t) kept, text.end(), '\n');
        text = text.substr (0, kept) + "\n... " + std::to_string (lines) + " more lines; ask for fewer objects or raise max";
    }

    return text;
}

/** Settings of any kind of object with exactly this name, such as "sidechain". */
static std::string settingsCalled (const std::string& name)
{
    std::string text;
    for (auto& p : Registry::get().properties())
        if (p.name == name) text += "\n" + std::string (kindName (p.kind)) + "." + p.name + ": " + p.doc;
    return text;
}

std::string help (const std::string& topic)
{
    auto& registry = Registry::get();

    const auto describeCommand = [] (const CommandInfo& c)
    {
        std::string text = c.signature() + "\n" + c.doc;
        for (auto& a : c.arguments) text += "\n  " + a.name + ": " + a.doc;
        return text + "\nexample: " + c.example;
    };

    if (auto* command = registry.findCommand (topic))
        return describeCommand (*command);

    if (topic == "notes" || topic == "notation")
        return "Lines are lanes: 'Kick: 1 2.75 | 1 2.5'. | starts the next bar; beats count from 1 in each bar.\n"
               "event = [>][pitch@]beat[:length][vN][*rolls]; length in beats, default .25\n"
               "1..4.5/.5 repeats every .5 beat; 1+1/3 is a triplet; *6 splits the length into 6 hits; v60-110 ramps them\n"
               "> slides the sounding note; [C4 E4]@1:4 or {F#m9,o3}@1:4 is a chord; % repeats the bar, %*3 three times; - is empty\n"
               "%50 is a 50% chance; p-30 pan; f10 cents; m muted; u90 how fast the key is let go. Defaults for a lane: Hat(v90 .5): ...\n"
               "example: 'Kick: 1 2.75 | 1 2.5; Hat(v90): 1..4.5/.5 | 1..3.5/.5 4:1v110-50*8'";

    if (topic == "automation")
        return "Points are position=value, in song time and the value's own units: '1=-60dB 5=-6dB 8.3=0dB'\n"
               "5=8kHz~.5 bends the way to the next point: .1..1 starts slowly, -.1..-1 starts fast; 5=8kHz_ holds the value until the next point\n"
               "Frequencies move evenly in pitch, and choices and switches always hold. Quote values with spaces: 1=\"Low Pass\"\n"
               "automation.set(d2.cutoff, '5=200Hz 9=8kHz') draws a whole curve; with bars=5..9 it replaces only those bars\n"
               "automation.copy(d2.cutoff, bars=1..5, to=9) repeats bars; with on=d5.cutoff another value does the same\n"
               "clip.move and clip.copy leave automation where it is, unless they are given automation=on\n"
               "automation.clear(d2.cutoff, bars=5..9) removes points. read('d2.cutoff.automation'), read('t1.automation') show them";

    if (topic == "tempo" || topic == "meter")
        return "song.tempo and song.meter are how the song starts. tempo.set(at=33, bpm=128) changes it from there on; with over=8bar it gets there evenly\n"
               "meter.set(at=9, meter='3/4') changes the time signature at a bar line. tempo.clear(bars=9..17) and meter.clear(bars=9) remove changes\n"
               "read(tempo) shows both: 1=120 33..41=128 is a change over bars 33 to 40. Clips stay on their beats; a beat is a quarter note in any meter";

    if (topic == "remix" || topic == "warp")
        return "audio.add(t1, path, at=1, fit=on) brings a loop or a song to the song's tempo and key in one step; audio.fit(c4) does it to a clip that is there\n"
               "audio.lead(c4) does the opposite: the song takes the clip's tempo and key. audio.chop(c4) puts slices of it on keys\n"
               "mashup.make([file, file]) puts songs together in the tempo and key that change them least; order=after lets them follow each other, and mashup.handOver(c1, c2, over=8bar) goes from one to the next\n"
               "audio.pin(c4, at=2.05s, beat=5) moves one beat; audio.recount(c4, by=half); c4.stretch = drums|voice|song; audio.split(c4, into=hits|center); clip.bounce(c4); t1.frozen = on\n"
               "read(c4.analysis) tells its tempo, first bar, key and tuning. song.tempo and song.key are what clips are fitted to\n"
               "c4.warp = '0.41s=1 21.05s=33' says where beats are in the file, counted from 1; between markers the tempo is even\n"
               "c4.take = 2 plays another recording of the same place; read(c4) lists them. take=2/5 is the second of five\n"
               "c4.offset, c4.loopFrom and c4.loopTo choose the part in seconds";

    if (topic == "knobs" || topic == "controllers")
        return "knob.connect(d2.cutoff, cc=74) lets a knob of a MIDI controller move a value, saved with the project; everywhere=on is for all projects and the track being worked on\n"
               "knob.disconnect(d2.cutoff) takes it away again. read(knobs) lists them";

    if (topic == "library" || topic == "sounds")
    {
        std::string types;
        for (auto& t : library::soundTypes()) types += std::string (", ") + t.id;
        return "read(\"sounds('warm piano', kind=keys)\") lists what a track can play: presets, recordings, instruments and plugins. sound.add(name) adds a track with it, sound.use(name, on=t1) changes a track\n"
               "read(\"ready('trap', kind=drums)\") lists beats, fills, bass lines, chords and melodies; pattern.use(name, at=1) adds one\n"
               "kinds: " + library::Catalog::kindNames() + "\n"
               "read(\"library('dusty kick', type=kick, tempo=80..100, key=Fm)\") lists audio files in the user's folders; every part is optional\n"
               "types: loop, one shot" + types + "\n"
               "Use a path it gives with audio.add(track, path, at=1) or sampler.sample = path";
    }

    // "modulation" is both what moves settings and an effect
    // "clip" is not short for the clipper.
    const bool isKind = std::ranges::any_of (registry.properties(), [&] (auto& p) { return kindName (p.kind) == topic; });
    const auto aboutModulators = helpForModulation (topic), aboutDevice = isKind ? std::string() : helpForDevice (topic);
    if (! aboutModulators.empty() || ! aboutDevice.empty())
        return aboutModulators + (aboutModulators.empty() || aboutDevice.empty() ? "" : "\n\n") + aboutDevice;

    std::string properties;
    for (auto& p : registry.properties())
        if (kindName (p.kind) == topic)
            properties += "\n  " + p.name + ": " + p.doc + (printRange (p).empty() ? "" : ", " + printRange (p)) + (p.set ? "" : " (read only)");

    if (topic == kindName (Kind::clip))
    {
        properties += "\n  Audio clips also have:";
        for (auto& p : audioClipProperties()) properties += "\n  " + p.name + ": " + p.doc + (printRange (p).empty() ? "" : ", " + printRange (p));
    }

    std::string matches, named;

    // "swing" finds song.swing, pattern.swing and more; "track.swing" only that one.
    if (properties.empty() && ! topic.empty())
    {
        const auto find = [&] (const std::vector<PropertyInfo>& list)
        {
            for (auto& p : list)
                if (const auto whole = std::string (kindName (p.kind)) + "." + p.name; juce::String (whole).equalsIgnoreCase (juce::String (topic)) || juce::String (p.name).containsIgnoreCase (juce::String (topic)))
                    named += "\n  " + whole + ": " + p.doc + (printRange (p).empty() ? "" : ", " + printRange (p));
        };

        find (registry.properties());
        find (audioClipProperties());
    }

    for (auto& c : registry.commands())
        if (juce::String (c.id + " " + c.doc).containsIgnoreCase (juce::String (topic)))
            matches += "\n" + c.signature() + "\n  " + c.doc;

    if (const auto presets = presets::search (topic); ! topic.empty() && ! presets.empty())
        matches += "\npresets:\n" + listPresets (topic);

    if (const auto devices = devicesLike (topic); properties.empty() && ! devices.empty())
        return "devices:\n" + devices + "\nhelp() with a device's id tells its settings" + settingsCalled (topic) + (matches.empty() ? "" : "\ncommands:" + matches);

    if (! properties.empty()) return topic + " properties:" + properties + (matches.empty() ? "" : "\ncommands:" + matches);
    if (! named.empty())      return "properties:" + named + (matches.empty() ? "" : "\ncommands:" + matches);
    if (! matches.empty())    return "commands:" + matches;

    if (const auto now = currentName (topic); now != topic) return help (now);

    std::string all;
    for (auto& c : registry.commands()) all += (all.empty() ? "" : " ") + c.id;
    return "nothing about '" + topic + "'. Topics: notes, automation, modulation, tempo, remix, knobs, sounds, song, track, pattern, clip, device, devices.\n"
           "People see patterns as clips, and devices as instruments and effects.\nCommands: " + all;
}
}
