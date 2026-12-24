#include "Listening.h"
#include "base/Text.h"
#include "engine/EngineHost.h"
#include "engine/ProjectFile.h"
#include "mcp/ProposalText.h"
#include "model/Clips.h"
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

/** Only what moved enough to matter. */
std::string differences (const MixReport& now, const MixReport& before, bool withMasking)
{
    constexpr float enough = 0.5f, enoughMasking = 0.1f;
    constexpr int maxPairs = 5;
    std::string text;

    const auto compare = [&] (const char* name, float a, float b)
    {
        if (std::abs (a - b) >= enough) text += std::string (text.empty() ? "" : ", ") + name + " " + oneDecimal (a - b, true);
    };

    compare ("LUFS", now.loudness, before.loudness);
    compare ("true peak", now.truePeak, before.truePeak);
    compare ("crest", now.crest, before.crest);
    for (std::size_t i = 0; i < now.bands.size(); ++i) compare (MixReport::bandNames[i], now.bands[i], before.bands[i]);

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
    if (analysis != nullptr) return;
    std::erase_if (jobs, [] (auto& job) { return job.call.isCanceled->load(); });
    if (jobs.empty()) return stopTimer();

    if (const auto status = start (jobs.front().call.arguments); ! status) return finish ({ "error: " + status.error().message, true });
    startTimer (250);
}

Status Listening::start (const Json& arguments)
{
    BarRange bars = busiestBars (session.project(), usualBars);

    if (const auto text = arguments.value ("bars", std::string()); ! text.empty())
    {
        const auto range = commands::ValueType<BarRange>::read ({ script::Expression::Type::word, text, {} }, { session.project(), {} }, commands::Unit::none);
        if (! range) return range.error();
        bars = *range;
    }

    if (bars.end - bars.first > maxBars) return Error { "that is more than " + std::to_string (maxBars) + " bars; ask for fewer" };

    // What a proposal would make of the project, on a copy that never plays.
    std::unique_ptr<commands::Session> proposed;
    std::string name = "r" + std::to_string (session.revision());

    if (const auto text = arguments.value ("proposal", std::string()); ! text.empty())
    {
        const auto number = parseProposal (text);
        const auto* proposal = number ? proposals.find (*number) : nullptr;
        if (proposal == nullptr) return Error { "there is no proposal " + quoteUnlessWord (text) };
        auto copy = openProject (session.project().edit().engine, projectfile::capture (session.project()).state);
        if (copy == nullptr) return Error { "the project could not be copied" };
        proposed = std::make_unique<commands::Session> (std::move (copy));
        if (const auto done = proposed->run (proposal->script, proposals.optionsFor (proposal->label, proposal->author)); ! done) return Error { proposal->name() + " no longer works: " + done.error().message };
        name = proposal->name() + " on " + name;
    }

    const auto& project = proposed != nullptr ? proposed->project() : session.project();
    std::set<int> among;

    for (auto& item : juce::StringArray::fromTokens (juce::String (juce::CharPointer_UTF8 (arguments.value ("tracks", std::string()).c_str())), ",", "\"'"))
    {
        const auto track = project.find (item.trim().unquoted().toStdString(), { Kind::track });
        if (! track) return track.error();
        among.insert (track->number);
        for (auto* channel : Project::channelsOf (*project.track (track->number))) among.insert (Project::numberOf (channel->state));
    }

    auto next = MixAnalysis::create (project, { project.toTicks ({ bars.first }), project.toTicks ({ bars.end }) }, among);
    if (! next) return next.error();
    analysis = std::move (*next);

    // A part that can't be heard would otherwise look like a quiet one.
    std::string missing;
    for (auto& file : projectfile::missingFiles (project)) missing += "\nnot heard: " + quoteUnlessWord (file.getFileName().toStdString()) + " is missing";
    for (auto& sound : projectfile::missingSounds (project)) missing += "\nnot heard: " + sound;

    analysis->start ([this, name, bars, missing, showsStrips = arguments.value ("show", std::string()) == "mixer", among = std::move (among)] (const Result<MixReport>& report)
    {
        if (! report) return finish ({ "error: " + report.error().message, true });
        Heard heard { name, bars, among, *report };
        const auto text = (showsStrips ? describeStrips (heard) : describe (heard)) + missing;
        last = std::move (heard);
        finish ({ text });
    });

    return Ok {};
}

void Listening::finish (ToolResult result)
{
    analysis.reset();
    auto job = std::move (jobs.front());
    jobs.pop_front();
    if (! *job.call.isCanceled) job.reply (std::move (result));

    // Later, so that a row of calls that fail doesn't pile up on the stack.
    startTimer (jobs.empty() ? 250 : 1);
}

void Listening::timerCallback()
{
    if (analysis == nullptr) return startNext();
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
    constexpr std::size_t maxTracks = 10, maxCovers = 5;
    const auto& r = heard.report;
    std::string text = heard.name + " bars " + std::to_string (heard.bars.first) + ".." + std::to_string (heard.bars.end);
    if (r.tracks.empty()) return text + "\nsilent";

    text += "\nlevel: " + oneDecimal (r.loudness) + " LUFS, short-term max " + oneDecimal (r.loudestShortTerm) + ", true peak " + oneDecimal (r.truePeak)
              + " dB, range " + oneDecimal (r.range) + " LU, crest " + oneDecimal (r.crest) + " dB\ndB vs pink noise:";
    for (std::size_t i = 0; i < r.bands.size(); ++i) text += std::string (" ") + MixReport::bandNames[i] + " " + oneDecimal (r.bands[i], true);
    text += "\nstereo: side " + percent (r.sideShare) + ", correlation " + juce::String (r.correlation, 2).toStdString() + ", below 160Hz " + juce::String (r.lowCorrelation, 2).toStdString();

    text += "\ntracks, LUFS and share:";
    for (std::size_t i = 0; i < std::min (maxTracks, r.tracks.size()); ++i)
        text += std::string (i == 0 ? " " : "; ") + trackRef (r.tracks[i].number) + " " + quoteText (r.tracks[i].name) + " " + oneDecimal (r.tracks[i].loudness) + " " + percent (r.tracks[i].share);
    if (r.tracks.size() > maxTracks) text += "; " + std::to_string (r.tracks.size() - maxTracks) + " quieter";

    text += "\nmasking, estimated:";
    if (r.covers.empty()) text += " none";
    for (std::size_t i = 0; i < std::min (maxCovers, r.covers.size()); ++i) text += (i == 0 ? " " : "; ") + textOf (r.covers[i]);

    if (last && last->bars.first == heard.bars.first && last->bars.end == heard.bars.end)
        text += "\nsince " + last->name + ": " + differences (r, last->report, last->among == heard.among);
    return text;
}
}
