#include "ClipEdits.h"
#include "model/AudioClips.h"
#include "model/SongTime.h"
#include <algorithm>
#include <map>

namespace daw::commands
{
namespace
{
using notation::Ticks;

std::string printAt (const Project& p, Ticks t)     { return notation::printPosition (p.toPosition (t)); }

struct Part { Ticks start = 0, end = 0; };

/** Leaves of a clip only what none of these parts covers. They are in order. */
Status cutOut (Transaction& t, clips::Clip clip, const std::vector<Part>& covered)
{
    for (auto& c : covered)
    {
        if (c.end - clip.start < clips::touching || clip.end() - c.start < clips::touching) continue;
        const bool keepsStart = c.start - clip.start >= clips::touching, keepsEnd = clip.end() - c.end >= clips::touching;

        if (! keepsStart && ! keepsEnd)
        {
            t.removed ({ Kind::clip, clip.number });
            clips::remove (t.project, clip);
            return Ok {};
        }

        int rest = clip.number;

        if (keepsStart && keepsEnd)
        {
            const auto second = splitClip (t, clip, c.end);
            if (! second) return second.error();
            rest = second->number;
            clip = clips::find (t.project, clip.number);
        }

        if (keepsStart) trimClip (t, clip, clip.start, c.start);
        else            trimClip (t, clip, c.end, clip.end());
        if (! keepsEnd) return Ok {};
        clip = clips::find (t.project, rest);
    }

    return Ok {};
}
}

void trimClip (Transaction& t, const clips::Clip& clip, Ticks start, Ticks end)
{
    clips::trim (t.project, clip, start, end);
    const auto now = clips::find (t.project, clip.number);
    const Ref ref { Kind::clip, clip.number };

    if (now.start != clip.start)   t.changed (ref, "start", printAt (t.project, clip.start), printAt (t.project, now.start));
    if (now.length != clip.length) t.changed (ref, "len", notation::printTicks (clip.length), notation::printTicks (now.length));
    if (now.start != start || now.end() != end) t.notice (ref.toString() + " stops where its file does, from " + printAt (t.project, now.start) + " to " + printAt (t.project, now.end()));
}

Result<ClipRef> splitClip (Transaction& t, const clips::Clip& clip, Ticks at)
{
    const auto second = clips::copy (t.project, clip, clip.start);
    if (! second) return Error { "the clip has no track to play on" };
    clips::trim (t.project, clips::find (t.project, second->number), at, clip.end());
    trimClip (t, clip, clip.start, at);

    // Sound that goes on across the cut mustn't fade there.
    if (clip.audio != nullptr)
    {
        clip.audio->setFadeOut ({});
        clips::find (t.project, second->number).audio->setFadeIn ({});
    }
    else patterns::sharesChances (t.project, clips::find (t.project, second->number).notes, clip.notes);

    t.added (*second);
    return ClipRef { second->number };
}

void cropPattern (Transaction& t, int number)
{
    const auto clip = clips::find (t.project, number);
    const auto& placed = clip.notes;
    const auto pass = (Ticks) (juce::int64) placed.pattern[ids::length];
    if (pass <= 0) return;

    for (auto& [channel, notes] : patterns::notesIn (t.project, placed.pattern))
    {
        std::vector<notation::Note> kept;

        for (Ticks passStart = -placed.offset; passStart < clip.length; passStart += pass)
            for (auto note : notes)
            {
                if (note.start >= pass) continue;
                note.length = std::min (note.length, pass - note.start);
                note.start += passStart;
                if (note.start >= 0 && note.start < clip.length) kept.push_back (note);
            }

        std::sort (kept.begin(), kept.end());
        patterns::setNotes (t.project, placed.pattern, channel, kept);
    }

    patterns::setLength (t.project, placed.pattern, clip.length);
    patterns::setPosition (t.project, *patterns::findPlacement (t.project, number), clip.start, clip.length, 0);
    const Ref pattern { Kind::pattern, Project::numberOf (placed.pattern) };
    t.changed (pattern, "notes");
    t.changed (pattern, "len", notation::printTicks (pass), notation::printTicks (clip.length));
}

void crossfade (Transaction& t, const std::vector<int>& numbers)
{
    auto& p = t.project;
    const auto all = clips::all (p);
    const auto isChosen = [&] (const clips::Clip& c) { return std::ranges::find (numbers, c.number) != numbers.end(); };
    const auto secondsBetween = [&] (Ticks from, Ticks to) { return songtime::toTime (p.edit(), to) - songtime::toTime (p.edit(), from); };

    /** The overlap with a clip that this one follows, or that follows it. */
    const auto overlapOf = [&] (const clips::Clip& clip, bool isOut) -> std::pair<te::TimeDuration, bool>
    {
        for (auto& other : all)
        {
            if (other.audio == nullptr || other.number == clip.number || clips::ownerOf (p, other) != clips::ownerOf (p, clip) || other.mute || clip.mute) continue;
            const auto& first = isOut ? clip : other;
            const auto& second = isOut ? other : clip;
            if (first.start < second.start && first.end() - second.start >= clips::touching && first.end() < second.end())
                return { secondsBetween (second.start, first.end()), isChosen (clip) || isChosen (other) };
        }
        return {};
    };

    for (auto& clip : all)
        if (clip.audio != nullptr)
            for (const bool isOut : { false, true })
            {
                auto& audio = *clip.audio;
                const auto& mark = isOut ? ids::fadesOutOver : ids::fadesInOver;
                const auto [overlap, isWanted] = overlapOf (clip, isOut);
                const bool isFaded = audio.state.hasProperty (mark), isOver = isFaded && overlap <= te::TimeDuration();
                if (! isOver && ! (overlap > te::TimeDuration() && (isWanted || isFaded))) continue;

                if (isOut) { audio.setFadeOut (overlap); audio.setFadeOutType (isOver ? te::AudioFadeCurve::linear : te::AudioFadeCurve::convex); }
                else       { audio.setFadeIn (overlap);  audio.setFadeInType (isOver ? te::AudioFadeCurve::linear : te::AudioFadeCurve::convex); }
                if (isOver) audio.state.removeProperty (mark, &p.undo()); else audio.state.setProperty (mark, true, &p.undo());
                t.changed ({ Kind::clip, clip.number }, isOut ? "fadeOut" : "fadeIn");
            }
}

Status settleOver (Transaction& t, const std::vector<ClipRef>& refs, const std::optional<std::string>& over)
{
    if (! over || *over == "keep") return Ok {};
    if (*over != "cut" && *over != "fade") return Error { "over is cut, fade or keep" };

    std::vector<int> numbers;
    for (auto ref : refs) numbers.push_back (ref.number);
    if (*over == "fade") { crossfade (t, numbers); return Ok {}; }
    const auto winners = clips::find (t.project, numbers);

    std::map<int, std::vector<Part>> covered;       // by track
    for (auto& w : winners) covered[clips::ownerOf (t.project, w)].push_back ({ w.start, w.end() });
    for (auto& [owner, parts] : covered) std::sort (parts.begin(), parts.end(), [] (auto& a, auto& b) { return a.start < b.start; });

    // What is crossfaded stays so while its clips are trimmed or moved against each other.
    const auto areCrossfaded = [] (const clips::Clip& a, const clips::Clip& b)
    {
        const auto& first = a.start < b.start ? a : b;
        const auto& second = a.start < b.start ? b : a;
        return a.audio != nullptr && b.audio != nullptr && first.audio->state.hasProperty (ids::fadesOutOver) && second.audio->state.hasProperty (ids::fadesInOver)
                 && first.start < second.start && first.end() < second.end() && first.end() - second.start >= clips::touching;
    };

    const auto isFaded = [] (const clips::Clip& c) { return c.audio != nullptr && (c.audio->state.hasProperty (ids::fadesInOver) || c.audio->state.hasProperty (ids::fadesOutOver)); };
    const auto others = clips::find (t.project, clips::playingWith (t.project, winners));
    const bool haveFades = std::ranges::any_of (winners, isFaded) || std::ranges::any_of (others, isFaded);

    for (auto& clip : others)
    {
        if (std::ranges::any_of (winners, [&] (auto& w) { return clips::ownerOf (t.project, w) == clips::ownerOf (t.project, clip) && areCrossfaded (w, clip); })) continue;
        if (const auto parts = covered.find (clips::ownerOf (t.project, clip)); parts != covered.end())
            if (auto status = cutOut (t, clip, parts->second); ! status) return status;
    }

    if (haveFades) crossfade (t, {});           // they follow their clips, and end where those no longer overlap
    return Ok {};
}
}
