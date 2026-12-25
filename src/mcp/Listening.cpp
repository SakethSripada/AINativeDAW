#include "Listening.h"
#include "base/Text.h"
#include "engine/EngineHost.h"
#include "engine/ProjectFile.h"
#include "mcp/ProposalText.h"
#include "model/Clips.h"
#include "model/Sections.h"
#include <numeric>

namespace daw::mcp
{
using commands::BarRange;

namespace
{
std::string oneDecimal (float value, bool withSign = false)
{
    const auto rounded = std::round (value * 10.0f) / 10.0f;
    return (withSign && rounded >= 0 ? "+" : "") + juce::String (rounded == 0 ? 0.0f : rounded, 1).toStdString();
}

std::string percent (float share)       { return std::to_string (juce::roundToInt (share * 100.0f)) + "%"; }
std::string trackRef (int number)       { return Ref { Kind::track, number }.toString(); }

std::string hertz (float low, float high)
{
    return high >= 1000 ? oneDecimal (low / 1000) + "-" + oneDecimal (high / 1000) + "kHz"
                        : std::to_string (juce::roundToInt (low)) + "-" + std::to_string (juce::roundToInt (high)) + "Hz";
}

std::string textOf (const MixReport::Cover& c)
{
    return trackRef (c.by) + ">" + trackRef (c.covered) + " " + hertz (c.lowest, c.highest) + " " + percent (c.share);
}

/** Null if the track is silent. */
const SoundReport* soundOf (const MixReport& r, std::optional<int> track)
{
    if (! track) return r.tracks.empty() ? nullptr : &r;
    for (auto& t : r.tracks) if (t.number == *track) return &t.sound;
    return nullptr;
}

std::string bandsOf (const SoundReport& r)
{
    std::string text;
    for (std::size_t i = 0; i < r.bands.size(); ++i) text += std::string (" ") + MixReport::bandNames[i] + " " + oneDecimal (r.bands[i], true);
    return text;
}

std::string clock (double seconds)
{
    const int s = juce::roundToInt (seconds);
    return std::to_string (s / 60) + ":" + juce::String (s % 60).paddedLeft ('0', 2).toStdString();
}

std::optional<double> secondsOf (const std::string& text)
{
    const auto parts = juce::StringArray::fromTokens (juce::String (text), ":", {});
    if (parts.isEmpty() || parts.size() > 2) return {};
    double seconds = 0;
    for (auto& p : parts) { if (p.isEmpty() || ! p.containsOnly ("0123456789.")) return {}; seconds = seconds * 60.0 + p.getDoubleValue(); }
    return seconds;
}

/** Only what moved enough to matter. */
std::string differences (const MixReport& now, const MixReport& before, std::optional<int> track, bool withMasking)
{
    constexpr float enough = 0.5f, enoughMasking = 0.1f;
    constexpr int maxPairs = 5;
    std::string text;

    const auto compare = [&] (const char* name, float a, float b)
    {
        if (std::abs (a - b) >= enough) text += std::string (text.empty() ? "" : ", ") + name + " " + oneDecimal (a - b, true);
    };

    const auto *a = soundOf (now, track), *b = soundOf (before, track);
    if (a == nullptr || b == nullptr) return a == b ? "silent" : a == nullptr ? "silent now" : "silent before";

    compare ("LUFS", a->loudness, b->loudness);
    compare ("true peak", a->truePeak, b->truePeak);
    compare ("crest", a->crest, b->crest);
    for (std::size_t i = 0; i < a->bands.size(); ++i) compare (MixReport::bandNames[i], a->bands[i], b->bands[i]);
    compare ("lost in mono", a->lostInMono, b->lostInMono);
    if (std::abs (a->sideShare - b->sideShare) >= 0.02f) text += std::string (text.empty() ? "" : ", ") + "side " + percent (b->sideShare) + " to " + percent (a->sideShare);

    for (int pairs = 0; auto& old : before.covers)
    {
        if (! withMasking || pairs >= maxPairs) break;
        const auto same = std::find_if (now.covers.begin(), now.covers.end(), [&] (auto& c) { return c.by == old.by && c.covered == old.covered; });
        const float share = same != now.covers.end() ? same->share : 0.0f;
        if (std::abs (share - old.share) < enoughMasking) continue;
        ++pairs;
        text += std::string (text.empty() ? "" : ", ") + trackRef (old.by) + ">" + trackRef (old.covered) + " " + percent (old.share) + " to " + percent (share);
    }

    return text.empty() ? "nothing by more than 0.5 dB" : text;
}
}

namespace
{
/** What disappears where the two channels are added, and on speakers that play nothing deep. Only what someone would act on. */
std::string describeLosses (const MixReport& r, std::optional<int> track)
{
    constexpr float muchInMono = 1.5f, muchOnPhone = 10.0f;
    constexpr std::size_t most = 5;
    const auto* whole = soundOf (r, track);

    const auto list = [&] (float SoundReport::* loss, float enough)
    {
        std::string text = whole->*loss < 0.05f ? "nothing" : "-" + oneDecimal (whole->*loss) + " dB";
        if (track) return text;
        std::vector<std::pair<float, int>> worst;
        for (auto& t : r.tracks) if (t.sound.*loss >= enough) worst.emplace_back (t.sound.*loss, t.number);
        std::sort (worst.rbegin(), worst.rend());
        for (std::size_t i = 0; i < std::min (most, worst.size()); ++i) text += (i == 0 ? " (" : ", ") + trackRef (worst[i].second) + " -" + oneDecimal (worst[i].first);
        return worst.empty() ? text : text + ")";
    };

    return "\nlost in mono: " + list (&SoundReport::lostInMono, muchInMono) + "; on a phone's speaker: " + list (&SoundReport::lostOnPhone, muchOnPhone);
}

/** The sections, if the bars hold more than one of them, and otherwise a few bars at a time. */
std::vector<std::pair<notation::Ticks, std::string>> partsOf (const Project& project, BarRange bars)
{
    constexpr int maxParts = 16;
    const auto start = project.toTicks ({ bars.first }), end = project.toTicks ({ bars.end });
    const auto map = project.bars();
    const auto barsText = [&] (int from, int to) { return std::to_string (from) + ".." + std::to_string (to); };
    std::vector<std::pair<notation::Ticks, std::string>> result;

    for (auto& s : sections::all (project))
        if (s.end > start && s.start < end)
        {
            const auto from = std::max (s.start, start), to = std::min (s.end, end);
            if (result.empty() && from > start) result.emplace_back (start, barsText (bars.first, map.barAt (from)));
            result.emplace_back (from, quoteText (s.name) + " " + barsText (map.barAt (from), map.barAt (to - 1) + 1));
        }

    if (result.size() > 1) return result;
    result.clear();
    int step = 1;
    while ((bars.end - bars.first + step - 1) / step > maxParts) step *= 2;
    for (int bar = bars.first; bar < bars.end; bar += step) result.emplace_back (project.toTicks ({ bar }), barsText (bar, std::min (bar + step, bars.end)));
    return result;
}
}

BarRange busiestBars (const Project& project, int count)
{
    const auto map = project.bars();
    std::vector<int> playing;

    for (auto& clip : clips::all (project))
    {
        if (clip.mute) continue;
        const auto first = (std::size_t) (map.barAt (clip.start) - 1), end = (std::size_t) map.barAt (clip.end() - 1);
        if (playing.size() < end) playing.resize (end);
        for (auto i = first; i < end; ++i) ++playing[i];
    }

    const int length = (int) playing.size();
    if (length <= count) return { 1, juce::jmax (2, length + 1) };

    // Music is mostly written in fours.
    int best = 0, most = -1;
    for (int start = 0; start + count <= length; start += 4)
        if (const int sum = std::accumulate (playing.begin() + start, playing.begin() + start + count, 0); sum > most) { best = start; most = sum; }
    return { best + 1, best + count + 1 };
}

Listening::~Listening()
{
    analysis.reset();
    for (auto& job : jobs) job.reply ({ "error: the project was closed", true });
}

void Listening::call (ToolCall c, ToolHandler::Reply reply)
{
    jobs.push_back ({ std::move (c), std::move (reply) });
    startNext();
}

void Listening::startNext()
{
    if (request) return;
    std::erase_if (jobs, [] (auto& job) { return job.call.isCanceled->load(); });
    if (jobs.empty()) return stopTimer();

    if (const auto status = start (jobs.front().call.arguments); ! status) return finish ({ "error: " + status.error().message, true });
    startTimer (250);
}

Result<Listening::Request> Listening::understand (const Json& arguments, std::string& name) const
{
    const auto textAt = [&] (const char* key) { return arguments.value (key, std::string()); };
    const auto& project = session.project();
    const bool isOverTime = textAt ("show") == "time";
    Request r;
    r.showsStrips = textAt ("show") == "mixer";
    r.bars = busiestBars (project, isOverTime ? maxBarsOverTime : usualBars);
    r.scriptOptions = proposals.optionsFor ("Listening", jobs.front().call.client.empty() ? "agent" : jobs.front().call.client);

    if (const auto text = textAt ("bars"); ! text.empty())
    {
        const auto range = commands::ValueType<BarRange>::read ({ script::Expression::Type::word, text, {} }, { project, {} }, commands::Unit::none);
        if (! range) return range.error();
        r.bars = *range;
    }

    if (const int most = isOverTime ? maxBarsOverTime : maxBars; r.bars.end - r.bars.first > most) return Error { "that is more than " + std::to_string (most) + " bars; ask for fewer" };

    if (const auto text = textAt ("proposal"); ! text.empty())
    {
        const auto number = parseProposal (text);
        const auto* proposal = number ? proposals.find (*number) : nullptr;
        if (proposal == nullptr) return Error { "there is no proposal " + quoteUnlessWord (text) };
        r.proposal = proposal->script;
        r.scriptOptions = proposals.optionsFor (proposal->label, proposal->author);
        name = proposal->name() + " on " + name;
    }

    if (arguments.contains ("tries")) for (auto& t : arguments["tries"]) r.tries.push_back (t.get<std::string>());

    if (const auto text = textAt ("reference"); ! text.empty())
    {
        const juce::String path (juce::CharPointer_UTF8 (text.c_str()));
        if (! juce::File::isAbsolutePath (path)) return Error { "reference must be the full path of an audio file" };
        const juce::File file (path);
        if (r.scriptOptions.mayUseFile && ! r.scriptOptions.mayUseFile (file)) return Error { "agents may not use files there; the user can allow the folder" };
        if (! file.existsAsFile()) return Error { "there is no file " + text };
        r.options.reference = MixAnalysis::Reference { file, {} };
    }

    if (const auto text = textAt ("referenceAt"); ! text.empty())
    {
        const auto seconds = secondsOf (text);
        if (! r.options.reference) return Error { "referenceAt needs a reference" };
        if (! seconds) return Error { "referenceAt must be a time such as 1:02" };
        r.options.reference->start = seconds;
    }

    return r;
}

/** The project as it is, or with the proposal and a script applied, on a copy that never plays. */
Result<std::unique_ptr<commands::Session>> Listening::copyWith (const std::string& script) const
{
    auto copy = openProject (session.project().edit().engine, projectfile::capture (session.project()).state);
    if (copy == nullptr) return Error { "the project could not be copied" };
    auto result = std::make_unique<commands::Session> (std::move (copy));

    for (auto& s : { request->proposal, script })
        if (! s.empty())
            if (const auto done = result->run (s, request->scriptOptions); ! done) return done.error();
    return result;
}

Status Listening::start (const Json& arguments)
{
    std::string name = "r" + std::to_string (session.revision());
    auto understood = understand (arguments, name);
    if (! understood) return understood.error();
    request = std::move (*understood);
    auto& r = *request;
    answer.clear();
    current.reset();
    nextTry = 0;

    std::unique_ptr<commands::Session> proposed;

    if (! r.proposal.empty())
    {
        auto copy = copyWith ({});
        if (! copy) return Error { arguments.value ("proposal", std::string()) + " no longer works: " + copy.error().message };
        proposed = std::move (*copy);
    }

    const auto& project = proposed != nullptr ? proposed->project() : session.project();

    const auto trackCalled = [&] (const juce::String& text) { return project.find (text.trim().unquoted().toStdString(), { Kind::track }); };
    const auto namesIn = [&] (const char* key) { return juce::StringArray::fromTokens (juce::String (juce::CharPointer_UTF8 (arguments.value (key, std::string()).c_str())), ",", "\"'"); };

    for (auto& item : namesIn ("tracks"))
    {
        const auto track = trackCalled (item);
        if (! track) return track.error();
        r.among.insert (track->number);
        for (auto* channel : Project::channelsOf (*project.track (track->number))) r.among.insert (Project::numberOf (channel->state));
    }

    if (const auto of = arguments.value ("of", std::string()); ! of.empty())
    {
        const auto track = trackCalled (juce::String (juce::CharPointer_UTF8 (of.c_str())));
        if (! track) return track.error();
        if (dynamic_cast<te::AudioTrack*> (project.track (track->number)) == nullptr) return Error { of + " is a group; ask for one of its tracks" };
        r.track = track->number;
    }

    // A part that can't be heard would otherwise look like a quiet one.
    for (auto& file : projectfile::missingFiles (project)) r.missing += "\nnot heard: " + quoteUnlessWord (file.getFileName().toStdString()) + " is missing";
    for (auto& sound : projectfile::missingSounds (project)) r.missing += "\nnot heard: " + sound;

    r.options.among = r.among;
    auto options = r.options;

    if (arguments.value ("show", std::string()) == "time")
        for (auto& [start, title] : partsOf (project, r.bars)) { options.parts.push_back (start); r.partNames.push_back (title); }

    return measure (project, std::move (options), [this, name] (const MixReport& report)
    {
        auto& r = *request;
        current = Heard { name, r.bars, r.among, r.track, report };
        answer = ! r.partNames.empty() ? name + describeParts (report, r.partNames) : r.showsStrips ? describeStrips (*current) : describe (*current);
        if (report.reference) answer += describeReference (report, r.options.reference->file.getFileName().toStdString());
        answer += r.missing;
        last = current;
        measureNextTry();
    });
}

Status Listening::measure (const Project& project, MixAnalysis::Options options, std::function<void (const MixReport&)> use)
{
    auto next = MixAnalysis::create (project, { project.toTicks ({ request->bars.first }), project.toTicks ({ request->bars.end }) }, std::move (options));
    if (! next) return next.error();
    analysis = std::move (*next);

    analysis->start ([this, use = std::move (use)] (const Result<MixReport>& report)
    {
        if (! report) return finish ({ "error: " + report.error().message, true });
        use (*report);
    });

    return Ok {};
}

/** Each try is measured like the first time and held against it. */
void Listening::measureNextTry()
{
    while (nextTry < request->tries.size())
    {
        const auto& script = request->tries[nextTry++];
        const auto line = "\ntry " + std::to_string (nextTry) + ", " + quoteText (juce::String (juce::CharPointer_UTF8 (script.c_str())).replace ("\n", "; ").substring (0, 60).toStdString()) + ": ";

        auto copy = copyWith (script);
        if (! copy) { answer += line + "error: " + copy.error().message; continue; }

        MixAnalysis::Options options;
        options.among = request->among;

        const auto status = measure ((*copy)->project(), std::move (options), [this, line] (const MixReport& report)
        {
            const auto* sound = soundOf (report, request->track);
            answer += line + (sound != nullptr ? oneDecimal (sound->loudness) + " LUFS; changes: " : std::string()) + differences (report, current->report, request->track, true);
            measureNextTry();
        });

        if (status) return;
        answer += line + "error: " + status.error().message;
    }

    finish ({ answer });
}

void Listening::finish (ToolResult result)
{
    analysis.reset();
    request.reset();
    auto job = std::move (jobs.front());
    jobs.pop_front();
    if (! *job.call.isCanceled) job.reply (std::move (result));

    // Later, so that a row of calls that fail doesn't pile up on the stack.
    startTimer (jobs.empty() ? 250 : 1);
}

void Listening::timerCallback()
{
    if (! request) return startNext();
    if (*jobs.front().call.isCanceled) finish ({});
}

/** What the mixer shows, on one line. */
std::string Listening::describeStrips (const Heard& heard)
{
    constexpr std::size_t maxStrips = 40;
    const auto& r = heard.report;
    const auto nameOf = [] (Ref channel) { return channel.kind == Kind::master ? std::string ("master") : channel.toString(); };
    std::string text = heard.name + " bars " + std::to_string (heard.bars.first) + ".." + std::to_string (heard.bars.end) + ": ";
    if (r.strips.empty()) return text + "silent";
    text += oneDecimal (r.loudness) + " LUFS, short-term max " + oneDecimal (r.loudestShortTerm) + ", true peak " + oneDecimal (r.truePeak) + " | fader/peak/LUFS:";

    for (std::size_t i = 0; i < r.strips.size(); ++i)
    {
        const auto& s = r.strips[i];
        const bool isMaster = s.channel.kind == Kind::master;
        if (i < maxStrips || isMaster)
            text += " " + nameOf (s.channel) + (isMaster ? "" : " " + quoteUnlessWord (s.name)) + " " + oneDecimal (s.fader) + "/" + oneDecimal (s.truePeak) + "/" + oneDecimal (s.loudness) + (isMaster ? "" : ";");
    }

    if (r.strips.size() > maxStrips + 1) text += " (" + std::to_string (r.strips.size() - maxStrips - 1) + " more left out)";

    // The worst first, and only as many as someone would act on.
    std::vector<std::pair<float, std::string>> clipping, turnedDown;
    for (auto& s : r.strips) if (s.truePeak >= 0.05f) clipping.emplace_back (s.truePeak, nameOf (s.channel) + " +" + oneDecimal (s.truePeak));
    for (auto& d : r.reductions) turnedDown.emplace_back (d.most, Ref { Kind::device, d.device }.toString() + " " + quoteUnlessWord (d.name) + " on " + nameOf (d.channel) + " -" + oneDecimal (d.most));

    const auto worst = [] (std::vector<std::pair<float, std::string>>& list)
    {
        constexpr std::size_t most = 10;
        std::stable_sort (list.begin(), list.end(), [] (auto& a, auto& b) { return a.first > b.first; });
        std::string result;
        for (std::size_t i = 0; i < std::min (most, list.size()); ++i) result += (i == 0 ? " " : ", ") + list[i].second;
        if (list.size() > most) result += " and " + std::to_string (list.size() - most) + " more";
        return result.empty() ? " none" : result;
    };

    return text + " | reduction, most:" + worst (turnedDown) + " | over 0 dB:" + worst (clipping);
}

std::string Listening::describe (const Heard& heard) const
{
    constexpr std::size_t maxTracks = 10, maxCovers = 5, maxClashes = 3;
    const auto& r = heard.report;
    std::string text = heard.name + " bars " + std::to_string (heard.bars.first) + ".." + std::to_string (heard.bars.end);
    if (heard.track) text += ", only " + trackRef (*heard.track) + ", after its fader";
    const auto* s = soundOf (r, heard.track);
    if (s == nullptr) return text + "\nsilent";

    text += "\nlevel: " + oneDecimal (s->loudness) + " LUFS, short-term max " + oneDecimal (s->loudestShortTerm) + ", true peak " + oneDecimal (s->truePeak)
              + " dB, range " + oneDecimal (s->range) + " LU, crest " + oneDecimal (s->crest) + " dB\ndB vs pink noise:" + bandsOf (*s);
    text += "\nstereo: side " + percent (s->sideShare) + ", correlation " + juce::String (s->correlation, 2).toStdString() + ", below 160Hz " + juce::String (s->lowCorrelation, 2).toStdString();
    text += describeLosses (r, heard.track);

    if (! heard.track)
    {
        text += "\ntracks, LUFS and share:";
        for (std::size_t i = 0; i < std::min (maxTracks, r.tracks.size()); ++i)
            text += std::string (i == 0 ? " " : "; ") + trackRef (r.tracks[i].number) + " " + quoteText (r.tracks[i].name) + " " + oneDecimal (r.tracks[i].loudness) + " " + percent (r.tracks[i].share);
        if (r.tracks.size() > maxTracks) text += "; " + std::to_string (r.tracks.size() - maxTracks) + " quieter";
    }

    std::vector<MixReport::Cover> covers;
    std::copy_if (r.covers.begin(), r.covers.end(), std::back_inserter (covers), [&] (auto& c) { return ! heard.track || c.by == *heard.track || c.covered == *heard.track; });
    text += "\nmasking, estimated:";
    if (covers.empty()) text += " none";
    for (std::size_t i = 0; i < std::min (maxCovers, covers.size()); ++i) text += (i == 0 ? " " : "; ") + textOf (covers[i]);

    for (std::size_t i = 0; const auto& c : r.lowClashes)
    {
        if (heard.track && c.first != *heard.track && c.second != *heard.track) continue;
        if (++i > maxClashes) break;
        text += (i == 1 ? "\ncancel below 150Hz: " : "; ") + trackRef (c.first) + " with " + trackRef (c.second) + " " + oneDecimal (c.now) + " dB";
        text += ", " + oneDecimal (c.best, true) + " with " + trackRef (c.second) + " " + oneDecimal (std::abs (c.delay)) + "ms " + (c.delay < 0 ? "earlier" : "later") + " (delay)";
        if (c.flipped > c.now) text += ", " + oneDecimal (c.flipped, true) + " with it inverted";
    }

    if (last && last->bars.first == heard.bars.first && last->bars.end == heard.bars.end && last->track == heard.track && last->name != heard.name)
        text += "\nsince " + last->name + ": " + differences (r, last->report, heard.track, last->among == heard.among);
    return text;
}

std::string Listening::describeParts (const MixReport& r, const std::vector<std::string>& names)
{
    constexpr std::size_t maxTracks = 4;
    std::string text = " over time, LUFS/true peak | dB vs pink noise in";
    for (auto* band : MixReport::bandNames) text += std::string (" ") + band;
    text += " | side | loudest tracks, LUFS";

    for (std::size_t i = 0; i < std::min (names.size(), r.parts.size()); ++i)
    {
        const auto& p = r.parts[i];
        text += "\n" + names[i] + ": ";
        if (p.tracks.empty()) { text += "silent"; continue; }
        text += oneDecimal (p.mix.loudness) + "/" + oneDecimal (p.mix.truePeak) + " |";
        for (const float band : p.mix.bands) text += " " + std::to_string (juce::roundToInt (band));
        text += " | " + percent (p.mix.sideShare) + " |";
        for (std::size_t t = 0; t < std::min (maxTracks, p.tracks.size()); ++t) text += " " + trackRef (p.tracks[t].first) + " " + oneDecimal (p.tracks[t].second);
    }

    return text;
}

/** The balance is a share of the whole, so it can be compared however loud the two are. */
std::string Listening::describeReference (const MixReport& r, const std::string& file)
{
    const auto& other = r.reference->sound;
    std::string text = "\nreference " + quoteText (file) + " " + clock (r.reference->start) + ".." + clock (r.reference->end) + ": " + oneDecimal (other.loudness) + " LUFS, true peak " + oneDecimal (other.truePeak)
                         + ", range " + oneDecimal (other.range) + ", crest " + oneDecimal (other.crest) + ", side " + percent (other.sideShare)
                         + "\nthis song against it, as if equally loud:";
    for (std::size_t i = 0; i < r.bands.size(); ++i) text += std::string (" ") + MixReport::bandNames[i] + " " + oneDecimal (r.bands[i] - other.bands[i], true);
    return text + " dB; crest " + oneDecimal (r.crest - other.crest, true) + " dB, side " + percent (r.sideShare) + " against " + percent (other.sideShare);
}
}
