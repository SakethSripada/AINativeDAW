#include "ChangeText.h"
#include "commands/ModulationCommands.h"
#include "model/Clips.h"
#include "ui/support/NoteEdits.h"
#include "ui/support/TimeText.h"
#include "ui/support/Workspace.h"

namespace daw::ui
{
namespace
{
using commands::Change;
using Type = Change::Type;

juce::String counted (int number, const juce::String& thing)        { return juce::String (number) + " " + thing + (number == 1 ? "" : "s"); }

/** "-3dB" with a real minus sign and a space before the unit. Other values are words and stay as they are. */
juce::String valueText (const std::string& value)
{
    const auto text = toJuce (value);
    const auto unit = text.trimCharactersAtStart ("+-.0123456789");
    const auto number = text.dropLastCharacters (unit.length());
    if (! number.containsAnyOf ("0123456789") || unit.containsAnyOf (" 0123456789")) return text;
    const bool isJoined = unit.isEmpty() || unit == "%" || unit.startsWithChar (':');
    return number.replaceCharacter ('-', 0x2212) + (isJoined ? "" : " ") + unit;
}

/** Property names are short, for scripts. */
juce::String wordsFor (const std::string& property)
{
    static const std::map<std::string, const char*> known { { "vol", "Volume" }, { "len", "Length" }, { "place", "Order" }, { "root", "Root note" } };
    if (const auto w = known.find (property); w != known.end()) return w->second;
    const auto text = toJuce (property).replaceCharacters (".-_", "   ");
    return text.substring (0, 1).toUpperCase() + text.substring (1);
}
}

int ChangeText::trackOf (const Change& c) const
{
    const auto ownerOf = [] (const Scene& scene, Ref ref)
    {
        const auto* clip = ref.kind == Kind::clip ? scene.clip (ref.number) : nullptr;
        const auto* pattern = ref.kind == Kind::pattern ? scene.pattern (ref.number) : nullptr;
        return clip != nullptr ? clip->owner : pattern != nullptr ? pattern->owner : 0;
    };

    if (c.object.kind == Kind::track) return c.object.number;

    if (c.object.kind == Kind::device)
    {
        const auto* device = project.device (c.object.number);
        const auto* track = device != nullptr ? device->getOwnerTrack() : nullptr;
        return track != nullptr ? Project::numberOf (track->state) : 0;
    }

    if (c.object.kind == Kind::modulator)
    {
        for (auto* p : { &project, &old })
            if (const auto* m = dynamic_cast<const modulation::Modulator*> (p->modulator (c.object.number)))
                if (const auto channel = commands::channelOf (*p, *m); channel.kind == Kind::track) return channel.number;
        return 0;
    }

    // Audio clips aren't in the scenes.
    if (c.object.kind == Kind::clip)
        for (auto* p : { &project, &old })
            if (const auto clip = clips::find (*p, c.object.number); clip.audio != nullptr && clip.audio->getTrack() != nullptr) return Project::numberOf (clip.audio->getTrack()->state);

    const int track = ownerOf (next, c.object);
    return track != 0 ? track : ownerOf (now, c.object);
}

/** Of a clip that is there afterward. */
std::optional<Ticks> ChangeText::startOf (const Change& c) const
{
    const auto clip = clips::find (project, c.object.number);
    return clip.number != 0 ? std::optional (clip.start) : std::nullopt;
}

juce::String ChangeText::describeValue (const Change& c) const
{
    auto name = wordsFor (c.property);
    if (c.object.kind == Kind::device || c.object.kind == Kind::modulator || c.object.kind == Kind::section) name = toJuce (project.nameOf (c.object)) + ": " + name.toLowerCase();
    if (c.object.kind == Kind::master) name = "Master " + name.toLowerCase();
    if (c.before.empty() && c.after.empty()) return name + " changed";
    if (c.before.empty()) return name + " " + valueText (c.after);
    return name + " " + valueText (c.before) + " to " + valueText (c.after);
}

juce::StringArray ChangeText::describe (const std::vector<Change>& changes) const
{
    juce::StringArray phrases;
    int newTracks = 0, lostTracks = 0, newClips = 0, lostClips = 0, movedClips = 0, resizedClips = 0, newNotes = 0, lostNotes = 0, changedNotes = 0;
    Ticks firstClip = 0;
    bool areSteps = true;
    juce::String variation;
    std::set<int> newTrackNumbers, swapped;
    std::set<Ref> finished;                                     // new devices and modulators that came with their settings
    std::map<std::pair<Ref, std::string>, Change> values;       // only the first and last value of each matter
    std::vector<std::pair<Ref, std::string>> order;

    const auto newDevices = std::count_if (changes.begin(), changes.end(), [] (auto& c) { return c.type == Type::added && c.object.kind == Kind::device; });

    // A few settings of something new were chosen for it, but the many of a finished sound say nothing.
    constexpr int mostChosen = 4;
    for (auto& c : changes) if (c.type == Type::added && (c.object.kind == Kind::device || c.object.kind == Kind::modulator)) finished.insert (c.object);
    if (std::count_if (changes.begin(), changes.end(), [&] (auto& c) { return c.type == Type::changed && finished.count (c.object) != 0; }) <= mostChosen) finished.clear();

    for (auto& c : changes)
    {
        const bool isAdded = c.type == Type::added, isRemoved = c.type == Type::removed;

        switch (c.object.kind)
        {
            case Kind::track:
                if (isAdded)        { ++newTracks; newTrackNumbers.insert (c.object.number); continue; }
                if (isRemoved)      { ++lostTracks; continue; }
                break;

            case Kind::clip:
                if (isAdded)
                {
                    if (const auto start = startOf (c); start && (newClips == 0 || *start < firstClip)) firstClip = *start;
                    ++newClips;
                    continue;
                }
                if (isRemoved)                  { ++lostClips; continue; }
                if (c.property == "start")      { ++movedClips; continue; }
                if (c.property == "len")        { ++resizedClips; continue; }
                if (c.property == "pattern")
                {
                    if (const auto* clip = next.clip (c.object.number)) if (const auto* p = next.pattern (clip->pattern)) variation = p->name;
                    continue;
                }
                break;

            case Kind::pattern:
                if (c.type != Type::changed) continue;          // its clips and notes say the same
                if (c.property == "notes")
                {
                    // Within one command, a note that goes while another comes is the same note, changed.
                    const int added = std::abs (std::atoi (c.after.c_str())), removed = std::abs (std::atoi (c.before.c_str())), both = std::min (added, removed);
                    changedNotes += both;
                    newNotes += added - both;
                    lostNotes += removed - both;
                    if (const auto* p = next.pattern (c.object.number))
                        for (auto& [channel, notes] : p->notes) if (steps::isMelodic (notes)) areSteps = false;
                    continue;
                }
                break;

            case Kind::device:
                if (isAdded || isRemoved) { phrases.add (toJuce (c.after) + (isAdded ? " added" : " removed")); continue; }
                break;

            case Kind::section:
                if (isAdded || isRemoved) { phrases.add ("Section " + toJuce (c.after) + (isAdded ? " added" : " removed")); continue; }
                break;

            case Kind::modulator:
                if (isAdded && newDevices > 0) continue;        // it belongs to the sound
                if (isAdded || isRemoved) { phrases.add (toJuce (c.after) + (isAdded ? " added" : " removed")); continue; }
                break;

            case Kind::song:
            case Kind::master:
                break;
        }

        if (newTrackNumbers.count (c.object.number) != 0 && c.object.kind == Kind::track && (c.property == "name" || c.property == "group")) continue;
        if (finished.count (c.object) != 0) continue;
        const std::pair key { c.object, c.property };
        if (const auto known = values.find (key); known != values.end()) known->second.after = c.after;
        else { values.emplace (key, c); order.push_back (key); }
    }

    const auto notesText = [&]
    {
        juce::StringArray parts;
        for (auto [number, what] : std::initializer_list<std::pair<int, const char*>> { { newNotes, " added" }, { lostNotes, " removed" }, { changedNotes, " changed" } })
            if (number > 0) parts.add ((parts.isEmpty() ? counted (number, areSteps ? "step" : "note") : juce::String (number)) + what);
        return parts.joinIntoString (", ");
    };

    juce::StringArray first;
    if (newTracks > 0)      first.add (newTracks == 1 ? juce::String ("New track") : counted (newTracks, "new track"));
    if (lostTracks > 0)     first.add (counted (lostTracks, "track") + " removed");
    if (newClips > 0)       first.add (counted (newClips, "clip") + " added, bar " + barText (next, firstClip));
    if (lostClips > 0)      first.add (counted (lostClips, "clip") + " removed");
    if (movedClips > 0)     first.add (counted (movedClips, "clip") + " moved");
    if (resizedClips > 0)   first.add (counted (resizedClips, "clip") + " made shorter or longer");
    if (newNotes + lostNotes + changedNotes > 0) first.add (notesText());
    if (variation.isNotEmpty())   first.add ("as " + variation);
    first.addArray (phrases);
    for (auto& key : order) first.add (describeValue (values.at (key)));
    return first;
}
}
