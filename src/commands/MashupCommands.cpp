#include "MashupCommands.h"
#include "audio/FileAnalysis.h"
#include "commands/AudioCommands.h"
#include "commands/AutomationCommands.h"
#include "commands/ClipCommands.h"
#include "commands/DeviceCommands.h"
#include "commands/Properties.h"
#include "commands/TrackCommands.h"
#include "commands/WarpCommands.h"
#include "library/SoundName.h"
#include "model/Clips.h"
#include "model/SongTime.h"

namespace daw::commands
{
namespace
{
using notation::Ticks;

constexpr double loopSeconds = 40;                      // files that are shorter are taken for loops, as audio.fit does

Status set (Transaction& t, Ref ref, std::string_view name, const std::string& value)
{
    const auto property = findProperty (t.project, ref, name);
    return property ? setProperty (t, ref, *property, value) : Status (property.error());
}

/** The first bar that begins at a time or after it. */
int barAfter (const notation::BarMap& bars, Ticks t)
{
    const int bar = bars.barAt (t);
    return bars.startOf (bar) < t ? bar + 1 : bar;
}

int nearestBar (const notation::BarMap& bars, Ticks t)
{
    const int bar = bars.barAt (t);
    return t - bars.startOf (bar) < bars.startOf (bar + 1) - t ? bar : bar + 1;
}

std::optional<MusicalKey> keyOf (const Project& p)
{
    return MusicalKey::parse (p.edit().state.getChildWithName (ids::project)["key"].toString());
}

/** Clips without notes don't make it a song. A new one begins with some. */
bool isUntouched (const Project& project)
{
    return std::ranges::all_of (clips::all (project), [&] (auto& c)
    {
        return c.audio == nullptr && std::ranges::all_of (patterns::notesIn (project, c.notes.pattern), [] (auto& lane) { return lane.second.empty(); });
    });
}

/** Gives a song that is still empty the tempo, the bars and the key of the plan. */
Status prepareSong (Transaction& t, const MashupPlan& plan, int beatsPerBar)
{
    const Ref song { Kind::song };
    const bool isEmpty = isUntouched (t.project);

    if (isEmpty && plan.tempo > 0)
    {
        if (auto status = songtime::setTempos (t.project, {}); ! status) return status;
        if (auto status = set (t, song, "tempo", printNumber (std::round (plan.tempo * 100.0) / 100.0, Unit::beatsPerMinute)); ! status) return status;
        if (beatsPerBar == 3)
            if (auto status = set (t, song, "meter", "3/4"); ! status) return status;
    }

    if (plan.key && ! keyOf (t.project)) return set (t, song, "key", plan.key->toText().toStdString());
    return Ok {};
}

/** A point of a curve at a place in the song. */
std::string point (const Project& p, Ticks at, const std::string& value)
{
    return notation::printPosition (p.toPosition (at)) + "=" + value;
}

/** Points in these bars only, as the clips around may have a handover of their own. */
Status draw (Transaction& t, Ref ref, const std::string& property, const std::vector<std::pair<Ticks, std::string>>& points)
{
    const auto bars = t.project.bars();
    std::string curve;
    for (auto& [at, value] : points) curve += (curve.empty() ? "" : " ") + point (t.project, at, value);
    const auto last = points.back().first;
    const BarRange range { bars.barAt (points.front().first), bars.barAt (last) + (bars.startOf (bars.barAt (last)) < last ? 1 : 0) };
    const auto done = AutomationSet::run (t, { { ref, property }, curve, range });
    return done ? Status (Ok {}) : Status (done.error());
}

/** The equalizer that a handover uses, which is the last on the track and belongs to it alone. */
Result<DeviceRef> bassOf (Transaction& t, TrackRef track)
{
    for (auto* device : t.project.devicesOn (track))
        if (device->state.hasProperty (ids::handOver)) return DeviceRef { Project::numberOf (device->state) };

    const auto added = addDevice (t, { .on = { Ref (track) }, .type = { "eq" } });
    if (! added) return added.error();
    t.project.device (added->number)->state.setProperty (ids::handOver, true, &t.project.undo());
    for (auto [name, value] : { std::pair ("b1.on", "on"), std::pair ("b1.type", "Low shelf"), std::pair ("b1.freq", "180Hz"), std::pair ("b1.gain", "0dB") })
        if (auto status = set (t, *added, name, value); ! status) return status.error();
    return *added;
}

Result<clips::Clip> audioClip (const Transaction& t, ClipRef ref)
{
    auto clip = clips::find (t.project, ref.number);
    if (clip.number == 0) return Error { "there is no " + Ref (ref).toString() };
    if (clip.audio == nullptr) return Error { Ref (ref).toString() + " has notes; a handover goes from one audio clip to another" };
    return clip;
}
}

//==============================================================================
Result<MashupSource> readMashupSource (te::Engine& engine, const juce::File& file)
{
    const auto info = audioclips::examine (engine, file);
    if (! info) return info.error();
    const auto found = audio::analyze (file);
    if (! found) return found.error();

    // What the name says counts for more, as it does for audio.fit, unless a whole song disagrees with it.
    const auto named = library::factsFrom (file.getFileNameWithoutExtension()).key;
    const double heard = (*found)->tempo;
    return MashupSource { file, { info->tempo && (heard <= 0 || info->seconds < loopSeconds) ? *info->tempo : heard, named ? named : (*found)->key }, info->seconds };
}

MashupPlan planFor (const Project& project, const std::vector<MashupSource>& sources, Ticks at)
{
    std::vector<MashupPart> parts;
    for (auto& s : sources) parts.push_back (s.part);
    const bool isEmpty = isUntouched (project);
    return planMashup (parts, isEmpty ? std::nullopt : std::optional (songtime::tempoAt (project.edit(), at)), keyOf (project));
}

std::string describeChange (const MashupPlan::Change& c)
{
    std::string text;
    if (const double percent = std::round ((c.speed - 1) * 1000.0) / 10.0; percent != 0) text = printNumber (std::abs (percent), Unit::percent) + (percent > 0 ? " faster" : " slower");
    if (c.semitones != 0) text += (text.empty() ? "" : ", ") + std::to_string (std::abs (c.semitones)) + (std::abs (c.semitones) == 1 ? " semitone " : " semitones ") + (c.semitones > 0 ? "up" : "down");
    return text.empty() ? "as it is" : text;
}

Result<Ok> MashupMake::run (Transaction& t, const Args& a)
{
    if (a.files.size() < 2) return Error { "a mashup takes two files or more" };
    const auto order = a.order.value_or ("together");
    if (order != "together" && order != "after") return Error { "order is together or after" };

    std::vector<MashupSource> sources;
    for (auto& path : a.files)
    {
        const auto file = readFilePath (t, path);
        if (! file) return file.error();
        auto source = readMashupSource (t.project.edit().engine, *file);
        if (! source) return source.error();
        sources.push_back (std::move (*source));
    }

    const auto at = a.at.value_or (notation::Position { 1 });
    const auto plan = planFor (t.project, sources, t.project.toTicks (at));
    const auto first = audio::analyze (sources.front().file);
    if (auto status = prepareSong (t, plan, first ? (*first)->beatsPerBar : 4); ! status) return status.error();
    if (plan.tempo <= 0) return Error { "none of these files has a beat that could be found, so there is nothing to bring together" };

    const auto start = t.project.toTicks (at);
    if (first && (*first)->beatsPerBar == 3 && t.project.bars().at (start).meter.bar() != 3 * notation::ticksPerBeat)
        t.notice ("'" + sources.front().file.getFileNameWithoutExtension().toStdString() + "' has bars of three beats and the song hasn't; set song.meter = 3/4 first to keep them together");
    t.notice (printNumber (std::round (plan.tempo * 100.0) / 100.0, Unit::beatsPerMinute) + (plan.key ? ", " + plan.key->toText().toStdString() : std::string()));

    std::vector<int> added;
    Ticks longest = 0, next = start;

    for (std::size_t i = 0; i < sources.size(); ++i)
    {
        const auto& source = sources[i];
        const auto name = source.file.getFileNameWithoutExtension();
        const auto track = TrackAdd::run (t, { .name = name.toStdString() });
        if (! track) return track.error();

        // Each starts on its first bar, and on a bar of the song.
        auto fit = fitTo (t.project, source.file, next, true);
        if (! fit) return fit.error();
        if (source.part.tempo <= 0) fit->reading.fileTempo = songtime::tempoAt (t.project.edit(), next);
        const auto* clip = audioclips::add (t.project, *dynamic_cast<te::AudioTrack*> (t.project.track (track->number)), source.file, name, next, {}, fit->reading);
        if (clip == nullptr) return Error { "'" + source.file.getFileName().toStdString() + "' could not be put on a track" };

        const ClipRef ref { Project::numberOf (clip->state) };
        t.added (ref);
        added.push_back (ref.number);
        t.notice (Ref (*track).toString() + " " + Ref (ref).toString() + " '" + name.toStdString() + "': " + describeChange (plan.changes[i]));

        if (order == "after" && i > 0)
        {
            const auto handed = MashupHandOver::run (t, { { added[i - 1] }, ref, {}, a.over, {} });
            if (! handed) return Error { "'" + name.toStdString() + "' can't take over: " + handed.error().message };
        }

        const auto placed = clips::find (t.project, ref.number);
        longest = std::max (longest, placed.length);
        if (order == "after") next = t.project.bars().startOf (barAfter (t.project.bars(), placed.end()));
    }

    // A loop goes on for as long as the longest of the others.
    if (order == "together")
        for (int number : added)
            if (const auto clip = clips::find (t.project, number); audioclips::readingOf (*clip.audio).loops && clip.length < longest)
                clips::trim (t.project, clip, clip.start, clip.start + longest);

    return Ok {};
}

Result<Ok> MashupHandOver::run (Transaction& t, const Args& a)
{
    const auto from = audioClip (t, a.from);
    if (! from) return from.error();
    auto to = audioClip (t, a.to);
    if (! to) return to.error();
    const TrackRef first { Project::numberOf (from->audio->getClipTrack()->state) }, second { Project::numberOf (to->audio->getClipTrack()->state) };
    if (first.number == second.number) return Error { "both clips are on " + Ref (first).toString() + "; a handover needs a track for each" };

    // Everything happens on bar lines.
    const auto bars = t.project.bars();
    const auto over = a.over.value_or (Beats { 0, 8 });
    const int lastBar = bars.barAt (from->end());
    const auto firstBar = [&]
    {
        if (a.at) return nearestBar (bars, t.project.toTicks (*a.at));
        return std::max (bars.barAt (from->start), over.bars > 0 ? lastBar - over.bars : bars.barAt (std::max<Ticks> (0, bars.startOf (lastBar) - over.ticks)));
    }();
    const auto start = bars.startOf (firstBar), end = bars.startOf (std::max (firstBar + 1, barAfter (bars, start + over.from (bars, start))));
    const auto middle = bars.snap (start + (end - start) / 2, notation::ticksPerBeat);
    if (start < from->start || start >= from->end()) return Error { Ref (a.to).toString() + " would start while " + Ref (a.from).toString() + " isn't playing" };

    if (to->start != start)
    {
        clips::move (t.project, *to, start);
        t.changed (a.to, "at", notation::printPosition (t.project.toPosition (to->start)), notation::printPosition (t.project.toPosition (start)));
        to = audioClip (t, a.to);
    }

    if (to->end() <= end) return Error { Ref (a.to).toString() + " is over before the handover is; make it shorter with over" };

    if (from->end() > end)
    {
        clips::trim (t.project, *from, from->start, end);
        t.changed (a.from, "len", notation::printTicks (from->length), notation::printTicks (end - from->start));
    }

    // The faders as they were set, whatever a handover before has made of them.
    const auto levelOf = [&] (TrackRef track) { return printNumber (std::round (Project::levelOf (*t.project.volumeOf (track)) * 100.0) / 100.0, Unit::decibels); };
    if (auto status = draw (t, second, "vol", { { start, "-60dB" }, { middle, levelOf (second) }, { end, levelOf (second) } }); ! status) return status.error();
    if (auto status = draw (t, first, "vol", { { start, levelOf (first) }, { middle, levelOf (first) }, { end, "-60dB" } }); ! status) return status.error();

    if (a.bass.value_or (true))
    {
        const auto going = bassOf (t, first), coming = bassOf (t, second);
        if (! going) return going.error();
        if (! coming) return coming.error();
        const auto changed = std::min (end, middle + notation::ticksPerBeat);
        if (auto status = draw (t, *going, "b1.gain", { { start, "0dB" }, { middle, "0dB" }, { changed, "-24dB" } }); ! status) return status.error();
        if (auto status = draw (t, *coming, "b1.gain", { { start, "-24dB" }, { middle, "-24dB" }, { changed, "0dB" } }); ! status) return status.error();
    }

    t.notice (Ref (a.from).toString() + " hands over to " + Ref (a.to).toString() + " in bars " + std::to_string (bars.barAt (start)) + ".." + std::to_string (bars.barAt (end)));
    return Ok {};
}

void addMashupCommands (Registry& r)
{
    r.add<MashupMake>();
    r.add<MashupHandOver>();
}
}
