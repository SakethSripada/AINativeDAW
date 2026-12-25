#include "ReadyPatternCommands.h"
#include "base/Text.h"
#include "commands/ClipCommands.h"
#include "commands/DrumLanes.h"
#include "commands/PatternCommands.h"
#include "commands/Properties.h"
#include "commands/SoundUse.h"
#include "commands/TrackSound.h"
#include "commands/Values.h"
#include "library/ReadyPatterns.h"
#include "model/Clips.h"
#include "model/Patterns.h"
#include <map>
#include <set>

namespace daw::commands
{
namespace
{
using library::ReadyPattern;
using notation::Note;
using notation::Ticks;

/** What a track of a group is called or plays, for each drum of a kit. The first that is there gets its notes. */
const std::map<std::string_view, std::vector<const char*>>& namesOfDrums()
{
    static const std::map<std::string_view, std::vector<const char*>> names
    {
        { "kick", { "kick" } }, { "kick2", {} }, { "snare", { "snare", "clap" } }, { "snare2", {} }, { "rim", { "rim" } }, { "clap", { "clap", "snare" } },
        { "hat", { "hat closed", "closed hat", "hat" } }, { "pedalHat", { "pedal" } }, { "openHat", { "hat open", "open hat" } }, { "lowTom", { "low tom", "tom" } }, { "midTom", { "mid tom", "tom" } },
        { "highTom", { "high tom", "tom" } }, { "crash", { "crash" } }, { "ride", { "ride" } }, { "shaker", { "shaker" } }, { "cowbell", { "cowbell" } }, { "bongo", { "bongo", "perc" } },
        { "highConga", { "conga", "perc" } }, { "lowConga", { "conga", "perc" } }, { "clave", { "clave" } }
    };
    return names;
}

/** Whether something with this name or drum can play a part, by one of the words for it. */
bool fits (const juce::String& name, std::string_view drum, const char* word)
{
    // "Hat open" also has "hat" in it.
    return name.containsIgnoreCase (word) && ! (drum == "hat" && name.containsIgnoreCase ("open"));
}

bool playsKit (const Project& p, const te::Track& track)
{
    const auto sound = soundOf (p, track);
    return sound && sound->second == "kit";
}

/** The track of a group that plays a drum: by its name, by the drum it plays, or else one with a whole kit. */
te::AudioTrack* trackFor (const Project& p, te::Track& group, std::string_view drum)
{
    for (const auto* wanted : namesOfDrums().at (drum))
    {
        for (auto* track : Project::channelsOf (group)) if (fits (track->getName(), drum, wanted)) return track;
        for (auto* track : Project::channelsOf (group)) if (const auto sound = soundOf (p, *track); sound && fits (juce::String (sound->second), drum, wanted)) return track;
    }

    for (auto* track : Project::channelsOf (group)) if (playsKit (p, *track)) return track;
    return nullptr;
}

/** The beat with its notes on the tracks of a group instead of the keys of a kit. */
Result<notation::ChannelNotes> spread (Transaction& t, te::Track& group, const std::vector<Note>& notes)
{
    notation::ChannelNotes result;
    std::set<std::string> left;

    for (auto& pad : kitLanes (0))
    {
        std::vector<Note> own;
        std::ranges::copy_if (notes, std::back_inserter (own), [&] (auto& n) { return n.pitch == pad.pitch; });
        if (own.empty()) continue;
        auto* track = trackFor (t.project, group, pad.name);
        if (track == nullptr) { left.insert (pad.name); continue; }

        // A clap and a snare at the same time on one track are one hit.
        auto& there = result[Project::numberOf (track->state)];
        for (auto n : own)
        {
            const bool isKit = playsKit (t.project, *track);
            if (! isKit) n.pitch = Project::rootPitch (*track);
            if (std::ranges::none_of (there, [&] (auto& other) { return other.start == n.start && other.pitch == n.pitch; })) there.push_back (n);
        }
        std::ranges::sort (there);
    }

    if (result.empty()) return Error { "none of the tracks in this group is a drum of the beat; leave out on= for a track with a kit" };
    std::string names;
    for (auto& name : left) names += (names.empty() ? "" : ", ") + name;
    if (! names.empty()) t.notice ("left out, because the group has no track for it: " + names);
    return result;
}

/** The part of a beat that the track of a single drum plays. */
Result<std::vector<Note>> partFor (const Project& project, const te::Track& track, const ReadyPattern& p, const std::vector<Note>& notes)
{
    const auto drum = juce::String (soundOf (project, track)->second);
    std::vector<Note> best;
    std::size_t bestRank = 100;

    // Its own name before one that would do, and only what the beat has.
    for (auto& pad : kitLanes (0))
    {
        std::vector<Note> own;
        std::ranges::copy_if (notes, std::back_inserter (own), [&] (auto& n) { return n.pitch == pad.pitch; });
        const auto& words = namesOfDrums().at (pad.name);
        const auto word = std::ranges::find_if (words, [&] (auto* w) { return fits (drum, pad.name, w) || fits (track.getName(), pad.name, w); });
        const auto rank = (std::size_t) (word - words.begin());
        if (own.empty() || word == words.end() || rank >= bestRank) continue;
        best = std::move (own);
        bestRank = rank;
    }

    if (best.empty()) return Error { "nothing in " + p.name + " is for '" + track.getName().toStdString() + "'; leave out on= for a track with a kit" };
    for (auto& n : best) n.pitch = Project::rootPitch (track);
    return best;
}

/** Takes away what the track plays in a stretch, so that a fill comes in place of the beat. */
Status makeRoom (Transaction& t, const te::Track& track, Ticks start, Ticks end)
{
    const auto map = t.project.bars();
    const auto overlapping = [&]
    {
        std::optional<patterns::Placement> found;
        for (auto& c : patterns::placements (t.project))
            if (c.start < end && c.start + c.length > start && patterns::ownerOf (t.project, clips::find (t.project, c.number).notes.pattern) == &track) found = c;
        return found;
    };

    while (const auto c = overlapping())
    {
        ClipRef inside { c->number };
        if (c->start < start)
        {
            const auto rest = ClipSplit::run (t, { inside, map.toPosition (start) });
            if (! rest) return rest.error();
            inside = *rest;
        }
        if (c->start + c->length > end)
            if (const auto rest = ClipSplit::run (t, { inside, map.toPosition (end) }); ! rest) return rest.error();
        if (const auto done = ClipDelete::run (t, { { inside } }); ! done) return done.error();
    }

    return Ok {};
}

Result<std::vector<Note>> notesOf (Transaction& t, const ReadyPattern& p)
{
    const bool isDrums = p.kind == "drums";
    const auto lanes = isDrums ? kitLanes (0) : std::vector<notation::Lane>();
    notation::NotesContext context;
    context.lanes = lanes;
    context.ticksPerBar = p.meter.bar();
    auto parsed = notation::parseNotes (p.notes, context);
    if (! parsed) return Error { p.name + ": " + parsed.error().message };
    auto notes = std::move ((*parsed)[0]);

    const auto songKey = findProperty (t.project, { Kind::song }, "key")->get (t.project, { Kind::song });
    if (const auto from = MusicalKey::parse (p.key), to = MusicalKey::parse (songKey); ! isDrums && from && to) moveToKey (notes, *from, *to);
    else if (! isDrums && ! songKey.empty()) t.notice ("the song's key, '" + songKey + "', isn't one that can be followed, so " + p.name + " stays in " + p.key);
    std::ranges::sort (notes);
    return notes;
}

/** The track that was asked for, or a new one. An empty one gets a sound that suits the pattern. */
Result<TrackRef> trackThatPlays (Transaction& t, const ReadyPattern& p, std::optional<TrackRef> wanted)
{
    if (! wanted) return SoundAdd::run (t, { p.sound, {}, {}, {} });
    const auto* track = t.project.track (wanted->number);
    if (track == nullptr) return Error { "there is no " + Ref (*wanted).toString() };

    const auto kind = kindOf (t.project, *track);
    const auto wrong = [&] (const char* why) { return Error { p.name + " can't go on " + Ref (*wanted).toString() + ", which " + why + "; leave out on= for a new track" }; };
    if (kind == TrackKind::audio || kind == TrackKind::returns)             return wrong ("plays no notes");
    if (Project::isGroup (*track) && p.kind != "drums")                     return wrong ("is a group");
    if (kind == TrackKind::melodic && p.kind == "drums" && soundOf (t.project, *track)) return wrong ("plays no drums");
    if (kind == TrackKind::drums && p.kind != "drums")                      return wrong ("plays drums");

    if (! Project::isGroup (*track) && ! soundOf (t.project, *track))
        if (const auto used = SoundUse::run (t, { p.sound, *wanted, {} }); ! used) return used.error();
    return *wanted;
}
}

void moveToKey (std::vector<Note>& notes, const MusicalKey& from, const MusicalKey& to)
{
    // Between four semitones down and seven up, so that basses don't sink out of hearing.
    const int up = (to.root - from.root + 24 + 4) % 12 - 4;
    const auto& source = from.scale();
    const auto& wanted = to.scale();

    // A scale with other than seven notes is reached by way of major or minor, whose steps the pattern has.
    const bool isDirect = source.size() == wanted.size();
    const auto& target = isDirect ? wanted : *dsp::findScale (wanted.contains (3, 0) && ! wanted.contains (4, 0) ? "minor" : "major");

    for (auto& n : notes)
    {
        const int below = source.nearest (n.pitch, from.root);

        // Which step of the scale it is, counted from the root below it, and how far beside that step.
        const int root = below - ((below - from.root) % 12 + 12) % 12;
        int step = 0;
        while (source.stepsFrom (root, from.root, step) < below) ++step;
        n.pitch = target.stepsFrom (root + up, to.root, step) + n.pitch - below;
        if (! isDirect) n.pitch = wanted.nearest (n.pitch, to.root);
    }

    // Scales with fewer notes can bring two of a chord together.
    std::ranges::sort (notes);
    const auto same = std::ranges::unique (notes, [] (auto& a, auto& b) { return a.start == b.start && a.pitch == b.pitch; });
    notes.erase (same.begin(), same.end());
}

Result<ClipRef> PatternUse::run (Transaction& t, const Args& a)
{
    const auto found = library::readyPattern (a.pattern);
    if (! found) return found.error();
    const auto& p = **found;
    auto notes = notesOf (t, p);
    if (! notes) return notes.error();

    // A song that has nothing in it yet takes the time signature of what it begins with.
    if (patterns::placements (t.project).empty() && t.project.bars().at (0).meter.bar() != p.meter.bar())
    {
        if (const auto done = findProperty (t.project, { Kind::song }, "meter")->set (t, { Kind::song }, p.meter.toString()); ! done) return done.error();
        t.notice ("the song is now in " + p.meter.toString() + ", as " + p.name + " is");
    }

    const auto track = trackThatPlays (t, p, a.on);
    if (! track) return track.error();
    auto& target = *t.project.track (track->number);

    Notes values;
    if (Project::isGroup (target))
    {
        auto lanes = spread (t, target, *notes);
        if (! lanes) return lanes.error();
        values.values = std::move (*lanes);
    }
    else
    {
        if (p.kind == "drums" && ! playsKit (t.project, target))
        {
            notes = partFor (t.project, target, p, *notes);
            if (! notes) return notes.error();
        }

        values.values = notation::ChannelNotes { { track->number, std::move (*notes) } };
    }

    const Beats length { notation::countBars (p.notes) * p.meter.bar() };
    const auto at = a.at.value_or (notation::Position { 1 });
    const auto map = t.project.bars();
    const auto start = map.toTicks (at);
    if (map.at (start).meter.bar() != p.meter.bar()) t.notice (p.name + " is in " + p.meter.toString() + ", which the song isn't there, so its bars and those of the song don't fall together");
    if (p.role == "fill")
        if (const auto done = makeRoom (t, target, start, start + (a.len ? a.len->from (map, start) : length.ticks)); ! done) return done.error();

    const auto clip = ClipAdd::run (t, { *track, at, a.len ? a.len : length, std::move (values), p.name, length });
    if (! clip) return clip.error();

    if (p.swing > 0)
    {
        const Ref pattern { Kind::pattern, Project::numberOf (clips::find (t.project, clip->number).notes.pattern) };
        if (auto done = findProperty (t.project, pattern, "swing")->set (t, pattern, std::to_string (p.swing) + "%"); ! done) return done.error();
    }

    return *clip;
}

Result<std::string> listReadyPatterns (std::string_view query)
{
    std::string words, kind;

    // The quotes are the ones of ready('trap', kind=drums).
    for (auto& part : juce::StringArray::fromTokens (juce::String::fromUTF8 (query.data(), (int) query.size()), " ,'\"", {}))
    {
        if (part.startsWith ("kind="))  kind = part.substring (5).toLowerCase().toStdString();
        else if (part.isNotEmpty())     words += (words.empty() ? "" : " ") + part.toStdString();
    }

    const auto found = library::findReadyPatterns (words, kind);
    std::string text;

    for (auto* p : found)
    {
        const int bars = notation::countBars (p->notes);
        text += (text.empty() ? "" : "\n") + quoteText (p->name) + " " + p->kind + (p->role.empty() ? "" : ", " + p->role) + ", " + std::to_string (bars) + (bars == 1 ? " bar, " : " bars, ") + (p->meter == notation::Meter() ? "" : p->meter.toString() + ", ")
                    + printNumber (p->tempo, Unit::none) + " bpm" + (p->swing > 0 ? ", swing " + std::to_string (p->swing) + "%" : "") + (p->chords.empty() ? "" : ", chords " + p->chords);
    }

    if (text.empty()) return Error { "no ready pattern has these words; kinds are drums, bass, chords and melody, and ready() lists all" };
    return text;
}

void addReadyPatternCommands (Registry& r)      { r.add<PatternUse>(); }
}
