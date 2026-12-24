#include "ChopCommands.h"
#include "base/Text.h"
#include "commands/DeviceCommands.h"
#include "commands/PatternCommands.h"
#include "commands/Properties.h"
#include "commands/TrackCommands.h"
#include "devices/SampleLoader.h"
#include "dsp/analysis/PitchDetector.h"
#include "dsp/sample/Slices.h"
#include "model/AudioClips.h"
#include "model/Clips.h"
#include "model/MusicalKey.h"

namespace daw::commands
{
namespace
{
using notation::Ticks;

constexpr int usualFirstKey = 36;                       // the slicer's own first note
constexpr std::size_t mostSlices = dsp::SliceList::capacity - 1;       // one more is what comes before the first cut

/** A place in the file that starts a slice, and when the clip gets there, from its start. */
struct Hit { Ticks at = 0; double seconds = 0; };

std::optional<Ticks> spacingOf (const std::string& by)
{
    for (int part = 1; part <= 32; part *= 2)
        if (by == "1/" + std::to_string (part)) return notation::ticksPerBeat * 4 / part;

    return {};
}

/** Every time the clip gets to one of these places, or starts somewhere else in the file. */
std::vector<Hit> hitsIn (const std::vector<audioclips::Timing::Line>& lines, Ticks start, Ticks end, const std::vector<double>& places)
{
    std::vector<Hit> hits;
    double expected = -1;

    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        const auto& line = lines[i];
        const auto stop = i + 1 < lines.size() ? lines[i + 1].at : end;

        // Lines also begin where only the tempo changes, which is no reason to cut.
        if (std::abs (line.seconds - expected) > 0.001) hits.push_back ({ line.at - start, line.seconds });
        expected = line.seconds + (double) (stop - line.at) * line.perTick;

        for (double place : places)
        {
            const auto at = line.at + (Ticks) std::llround ((place - line.seconds) / line.perTick);
            if (place > line.seconds && at > line.at && at < stop) hits.push_back ({ at - start, place });
        }
    }

    std::sort (hits.begin(), hits.end(), [] (auto& a, auto& b) { return a.at < b.at; });
    return hits;
}

/** The cuts for these hits. Each lies on the sample that the clip is at when a note there starts;
    half-way between two samples, notes take the earlier one. */
std::vector<double> cutsFor (std::vector<Hit>& hits, const audioclips::Timing& timing, Ticks start, double sampleRate)
{
    constexpr double same = 0.002;                      // seconds
    std::vector<double> cuts;

    for (auto& hit : hits)
    {
        const auto known = std::find_if (cuts.begin(), cuts.end(), [&] (double c) { return std::abs (c - hit.seconds) < same; });
        hit.seconds = known != cuts.end() ? *known : cuts.emplace_back ((double) std::llround (timing.secondsAt (start + hit.at) * sampleRate - 0.001) / sampleRate);
    }

    std::sort (cuts.begin(), cuts.end());
    return cuts;
}

Status set (Transaction& t, Ref ref, std::string_view name, const std::string& value)
{
    const auto property = findProperty (t.project, ref, name);
    return property ? setProperty (t, ref, *property, value) : Status (property.error());
}
}

Result<ClipRef> AudioChop::run (Transaction& t, const Args& a)
{
    const auto clip = clips::find (t.project, a.clip.number);
    if (clip.number == 0) return Error { "there is no " + Ref (a.clip).toString() };
    if (clip.audio == nullptr) return Error { Ref (a.clip).toString() + " has notes already; only audio clips can be chopped" };

    const auto by = a.by.value_or ("hits");
    const auto spacing = spacingOf (by);
    if (by != "hits" && ! spacing) return Error { "by is hits, 1/1, 1/2, 1/4, 1/8, 1/16 or 1/32" };

    const auto reading = audioclips::readingOf (*clip.audio);
    if (reading.reversed) return Error { Ref (a.clip).toString() + " is reversed; chop it first and set the slicer's reverse then" };

    const auto file = audioclips::fileOf (*clip.audio);
    const auto sample = devices::readSampleFile (file);
    if (! sample) return sample.error();

    const auto timing = audioclips::timingOf (*clip.audio);
    std::vector<double> places;
    std::vector<Hit> hits;

    if (spacing)
    {
        for (Ticks at = 0; at < clip.length; at += *spacing) hits.push_back ({ at, timing.secondsAt (clip.start + at) });
    }
    else
    {
        const auto source = dsp::SliceSource::analyze (*sample);
        const auto lines = timing.lines (clip.start, clip.end());

        // A slicer has a key for each slice, so hits elsewhere in a long file must not use them up.
        double from = std::numeric_limits<double>::max(), to = 0;
        for (std::size_t i = 0; i < lines.size(); ++i)
        {
            const auto stop = i + 1 < lines.size() ? lines[i + 1].at : clip.end();
            from = std::min (from, lines[i].seconds);
            to = std::max (to, lines[i].seconds + (double) (stop - lines[i].at) * lines[i].perTick);
        }
        std::erase_if (source->rhythm.onsets, [&, rate = (*sample)->sampleRate()] (auto& o) { return (double) o.frame < from * rate || (double) o.frame > to * rate; });

        for (auto& slice : dsp::findSlices (*source, {})) places.push_back ((double) slice.start / (*sample)->sampleRate());
        hits = hitsIn (lines, clip.start, clip.end(), places);
    }

    dsp::SliceEdits edits;
    edits.added = cutsFor (hits, timing, clip.start, (*sample)->sampleRate());

    // More hits than there are keys: beats, or else bars, are as good a way to play it.
    if (! spacing && edits.added.size() > mostSlices)
        for (auto [name, length] : { std::pair ("beats", notation::ticksPerBeat), std::pair ("bars", t.project.bars().at (clip.start).meter.bar()) })
        {
            const auto found = edits.added.size();
            std::vector<Hit> even;
            for (Ticks at = 0; at < clip.length; at += length) even.push_back ({ at, timing.secondsAt (clip.start + at) });
            auto cuts = cutsFor (even, timing, clip.start, (*sample)->sampleRate());
            if (cuts.size() > mostSlices) continue;
            hits = std::move (even);
            edits.added = std::move (cuts);
            t.notice (std::to_string (found) + " hits are more than there are keys, so it is cut at the " + name + " instead");
            break;
        }

    if (edits.added.size() > mostSlices)
        return Error { "that makes " + std::string (spacing ? "" : "at least ") + std::to_string (edits.added.size()) + " slices, and there are only keys for " + std::to_string (mostSlices) + "; split the clip first, or cut longer notes" };

    const auto slices = dsp::findSlices ({ .audio = *sample }, { .mode = dsp::SliceMode::manual }, edits);
    const bool hasLeadIn = ! edits.added.empty() && edits.added.front() > 0;          // what comes before the clip, one key below the first pad
    const int firstKey = std::min (usualFirstKey - (hasLeadIn ? 1 : 0), 128 - (int) slices.size());
    const auto keyOf = [&] (double seconds)
    {
        const auto frame = std::llround (seconds * (*sample)->sampleRate());
        const auto found = std::find_if (slices.begin(), slices.end(), [&] (auto& s) { return s.start == frame; });
        return firstKey + (int) (found - slices.begin());
    };

    std::vector<notation::Note> notes;
    for (std::size_t i = 0; i < hits.size(); ++i)
    {
        const auto end = i + 1 < hits.size() ? hits[i + 1].at : clip.length;
        if (end > hits[i].at) notes.push_back ({ .start = hits[i].at, .pitch = keyOf (hits[i].seconds), .length = end - hits[i].at, .velocity = 127 });
    }

    const auto name = clips::nameOf (clip) + " chops";
    const auto track = TrackAdd::run (t, { .name = name, .after = TrackRef { Project::numberOf (clip.audio->getClipTrack()->state) } });
    if (! track) return track.error();
    const auto device = DeviceAdd::run (t, { .on = { Ref (*track) }, .type = { "slicer" } });
    if (! device) return device.error();

    std::vector<std::pair<std::string_view, std::string>> settings {
        { "sample", file.getFullPathName().toStdString() }, { "slices", edits.toString() }, { "sliceMode", "Manual" }, { "playMode", "Gate" }, { "fadeOut", "1ms" } };
    if (firstKey != usualFirstKey) settings.push_back ({ "baseNote", std::to_string (firstKey) });
    if (reading.pitch != 0) settings.push_back ({ "pitch", printNumber (reading.pitch, Unit::semitones) });
    if (const auto gain = clip.audio->getGainDB(); gain != 0) settings.push_back ({ "level", printNumber (std::min (12.0f, gain), Unit::decibels) });

    for (auto& [property, value] : settings)
        if (auto status = set (t, *device, property, value); ! status) return status.error();

    Notes given;
    given.values = notation::ChannelNotes { { track->number, notes } };
    const auto result = ClipAdd::run (t, { *track, t.project.toPosition (clip.start), Beats { clip.length }, given, name });
    if (! result) return result.error();

    if (! clip.mute)
        if (auto status = set (t, a.clip, "mute", "on"); ! status) return status.error();

    t.notice (std::to_string (edits.added.size()) + " slices on " + pitchName (firstKey + (hasLeadIn ? 1 : 0)).toStdString() + " and up; " + Ref (a.clip).toString() + " is muted");
    return *result;
}

Result<Ok> SamplerFindRoot::run (Transaction& t, const Args& a)
{
    const auto property = findProperty (t.project, a.device, "sample");
    if (! property || ! findProperty (t.project, a.device, "root")) return Error { Ref (a.device).toString() + " is not a sampler" };
    const auto path = property->get (t.project, a.device);
    if (path == "none") return Error { Ref (a.device).toString() + " has no sample" };

    const auto sample = devices::readSampleFile (juce::File (juce::String::fromUTF8 (path.c_str())));
    if (! sample) return sample.error();
    const auto pitch = dsp::detectRootPitch (**sample);
    if (! pitch) return Error { "the sample has no clear pitch, as with most drums; set root yourself" };

    const double root = std::round (pitch->semitones), cents = std::round ((root - pitch->semitones) * 100.0);
    if (auto status = set (t, a.device, "root", printNumber (root, Unit::none)); ! status) return status;
    return set (t, a.device, "tune", printNumber (cents, Unit::none));
}

void addChopCommands (Registry& r)
{
    r.add<AudioChop>();
    r.add<SamplerFindRoot>();
}
}
