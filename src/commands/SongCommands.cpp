#include "SongCommands.h"
#include "base/Text.h"
#include "commands/Properties.h"
#include "model/MusicalKey.h"

namespace daw::commands
{
namespace
{
using notation::BarMap;
using notation::Ticks;
constexpr Ref song { Kind::song };

std::string printTempos (const Project& p, const BarMap& bars)
{
    std::string text;
    std::optional<double> last;
    const auto tempos = songtime::temposOf (p.edit());
    const auto place = [&] (Ticks t) { return notation::printPosition (bars.toPosition (t)); };

    for (std::size_t i = 0; i < tempos.size(); ++i)
    {
        const auto& c = tempos[i];

        // A glide that another tempo cuts off ends a tick before it.
        const auto endOf = [&] (std::size_t goal) { return tempos[goal].at + (goal + 1 < tempos.size() && tempos[goal + 1].at == tempos[goal].at + 1 ? 1 : 0); };
        if (last != c.bpm) text += (text.empty() ? "" : " ") + place (c.at) + "=" + printNumber (c.bpm);
        last = c.bpm;

        if (c.glides)
        {
            last = tempos[i + 1].bpm;
            text += " " + place (c.at) + ".." + place (endOf (i + 1)) + "=" + printNumber (*last);
        }
    }

    return text;
}

std::string printMeters (const BarMap& bars)
{
    std::string text;
    for (auto& c : bars.changes()) text += (text.empty() ? "" : " ") + std::to_string (c.bar) + "=" + c.meter.toString();
    return text;
}

Result<Ok> setTempos (Transaction& t, std::vector<songtime::TempoChange> tempos)
{
    const auto before = printTempos (t.project, t.project.bars());
    if (const auto set = songtime::setTempos (t.project, std::move (tempos)); ! set) return set.error();
    if (const auto after = printTempos (t.project, t.project.bars()); after != before) t.changed (song, "tempo", before, after);
    return Ok {};
}

void setMeters (Transaction& t, const BarMap& bars)
{
    const auto before = printMeters (t.project.bars());
    songtime::setMeters (t.project, bars);
    if (const auto after = printMeters (bars); after != before) t.changed (song, "meter", before, after);
}
}

void noticeRemoved (Transaction& t, const std::vector<songtime::TempoChange>& tempos, Ticks from, Ticks end)
{
    const auto bars = t.project.bars();
    std::vector<std::string> places;
    for (std::size_t i = 0; i < tempos.size(); ++i)
        if (const auto at = tempos[i].at; at >= from && at < end && ! (i + 1 < tempos.size() && tempos[i + 1].at == at + 1)) places.push_back (notation::printPosition (bars.toPosition (at)));
    if (places.empty()) return;

    std::string text = "removed the tempo change" + std::string (places.size() > 1 ? "s" : "") + " at ";
    for (std::size_t i = 0; i < places.size(); ++i) text += (i == 0 ? "" : i + 1 == places.size() ? " and " : ", ") + places[i];
    t.notice (text);
}

Result<Ok> TempoSet::run (Transaction& t, const Args& a)
{
    auto tempos = songtime::temposOf (t.project.edit());
    const auto bars = t.project.bars();
    const auto at = bars.toTicks (a.at), end = at + (a.over ? a.over->from (bars, at) : 0);
    const double before = songtime::tempoAt (t.project.edit(), at);

    if (std::ranges::none_of (tempos, [=] (auto& c) { return c.at == at; }) && ! a.over) songtime::cutAt (tempos, at);
    noticeRemoved (t, tempos, at + 1, end);
    std::erase_if (tempos, [&] (auto& c) { return c.at >= at && c.at <= end; });
    if (a.over) tempos.push_back ({ at, before, true });
    tempos.push_back ({ end, a.bpm });

    return setTempos (t, std::move (tempos));
}

Result<Ok> TempoClear::run (Transaction& t, const Args& a)
{
    const auto bars = t.project.bars();
    const auto from = std::max<Ticks> (1, a.at ? bars.toTicks (*a.at) : a.bars ? bars.startOf (a.bars->first) : 0);
    const auto end = a.at ? from + 1 : a.bars ? bars.startOf (a.bars->end) : std::numeric_limits<Ticks>::max();
    std::vector<songtime::TempoChange> kept;
    bool isGoalGone = false;

    for (auto& c : songtime::temposOf (t.project.edit()))
    {
        if (c.at >= from && c.at < end)
        {
            // A glide that this one cut off still gets as far, and stays there.
            if (! kept.empty() && kept.back().at == c.at - 1 && ! kept.back().glides) kept.back().at = c.at;
            else isGoalGone = true;
            continue;
        }

        if (isGoalGone && ! kept.empty()) kept.back().glides = false;       // there is nothing left to go to
        isGoalGone = false;
        kept.push_back (c);
    }

    return setTempos (t, std::move (kept));
}

Result<Ok> MeterSet::run (Transaction& t, const Args& a)
{
    const auto meter = notation::parseMeter (a.meter);
    if (! meter) return meter.error();
    if (a.at.beat != notation::ticksPerBeat) return Error { "a time signature starts with a bar; write at=" + std::to_string (a.at.bar) + " or at=" + std::to_string (a.at.bar + 1) };

    auto changes = t.project.bars().changes();
    std::erase_if (changes, [&] (auto& c) { return c.bar == a.at.bar; });
    changes.push_back ({ a.at.bar, *meter });
    setMeters (t, BarMap (std::move (changes)));
    return Ok {};
}

Result<Ok> MeterClear::run (Transaction& t, const Args& a)
{
    auto changes = t.project.bars().changes();
    std::erase_if (changes, [&] (auto& c) { return c.bar > 1 && (! a.bars || (c.bar >= a.bars->first && c.bar < a.bars->end)); });
    setMeters (t, BarMap (std::move (changes)));
    return Ok {};
}

std::string describeSongTime (const Project& p, bool isAskedFor)
{
    const auto bars = p.bars();
    const bool changesTempo = ! songtime::hasOneTempo (p.edit()), changesMeter = bars.changes().size() > 1;
    std::string text;
    if (changesTempo || isAskedFor) text = "tempo: " + printTempos (p, bars);
    if (changesMeter || isAskedFor) text += (text.empty() ? "" : " | ") + std::string ("meter: ") + printMeters (bars);
    return text;
}

void addSongCommands (Registry& r)
{
    r.add<TempoSet>();
    r.add<TempoClear>();
    r.add<MeterSet>();
    r.add<MeterClear>();

    auto tempo = numberProperty (Kind::song, "tempo", "Speed at the start of the song", { te::TempoSetting::minBPM, te::TempoSetting::maxBPM, Unit::beatsPerMinute },
        [] (const Project& p, Ref)                  { return songtime::temposOf (p.edit()).front().bpm; },
        [] (Transaction& t, Ref, double value)      
        {
            auto tempos = songtime::temposOf (t.project.edit());
            tempos.front().bpm = value;
            (void) songtime::setTempos (t.project, std::move (tempos));
        });
    tempo.set = [set = std::move (tempo.set)] (Transaction& t, Ref ref, const std::string& text) -> Status
    {
        if (auto status = songtime::checkCanSetTempos (t.project); ! status) return status;
        return set (t, ref, text);
    };
    r.add (std::move (tempo));

    r.add (textProperty (Kind::song, "meter", "Time signature at the start of the song, e.g. 4/4",
        [] (const Project& p, Ref) { return p.bars().changes().front().meter.toString(); },
        [] (Transaction& t, Ref, const std::string& text) -> Status
        {
            const auto meter = notation::parseMeter (text);
            if (! meter) return meter.error();
            auto changes = t.project.bars().changes();
            changes.front().meter = *meter;
            songtime::setMeters (t.project, notation::BarMap (std::move (changes)));
            return Ok {};
        }));

    r.add (textProperty (Kind::song, "key", "Key of the song, e.g. F#m or D dorian. Marks the note grid; chords and note effects can follow it",
        [] (const Project& p, Ref) { return p.edit().state.getChildWithName (ids::project)["key"].toString().toStdString(); },
        [] (Transaction& t, Ref, const std::string& text) -> Status
        {
            const auto key = text == "none" ? juce::String() : juce::String::fromUTF8 (text.c_str()).trim();
            if (key.isNotEmpty() && ! MusicalKey::parse (key)) return Error { quoteText (text) + " is not a key; write C, F#m, Bb minor or D dorian, or none" };
            t.project.edit().state.getChildWithName (ids::project).setProperty ("key", key, &t.project.undo());
            return Ok {};
        }));
}
}
