#include "ClipCommands.h"
#include "commands/AudioCommands.h"
#include "commands/Properties.h"
#include "model/ClipTakes.h"

namespace daw::commands
{
namespace
{
using notation::Ticks;

Error missing (Ref ref)                                         { return { "there is no " + ref.toString() }; }
std::string printAt (const Project& p, Ticks t)                 { return notation::printPosition (p.toPosition (t)); }

Result<std::vector<clips::Clip>> clipsFor (const Transaction& t, const std::vector<ClipRef>& refs)
{
    std::vector<int> numbers;
    for (auto ref : refs) numbers.push_back (ref.number);
    auto found = clips::find (t.project, numbers);

    for (std::size_t i = 0; i < found.size(); ++i)
        if (found[i].number == 0)
            return missing (refs[i]);

    return found;
}

Ticks firstStart (const std::vector<clips::Clip>& list)
{
    return std::min_element (list.begin(), list.end(), [] (auto& a, auto& b) { return a.start < b.start; })->start;
}

/** Makes these clips play a pattern that was just made for them. */
PatternRef givePattern (Transaction& t, const std::vector<patterns::Placement>& clips, const juce::ValueTree& pattern)
{
    const PatternRef ref { Project::numberOf (pattern) };
    t.added (ref);

    for (auto& c : clips)
    {
        patterns::setPattern (t.project, c, pattern);
        t.changed ({ Kind::clip, c.number }, "pattern", Ref { Kind::pattern, Project::numberOf (c.pattern) }.toString(), Ref (ref).toString());
    }

    return ref;
}

/** Trims and records what changed. An audio clip may stop short of what was asked. */
void trim (Transaction& t, const clips::Clip& clip, Ticks start, Ticks end)
{
    clips::trim (t.project, clip, start, end);
    const auto now = clips::find (t.project, clip.number);
    const Ref ref { Kind::clip, clip.number };

    if (now.start != clip.start)   t.changed (ref, "start", printAt (t.project, clip.start), printAt (t.project, now.start));
    if (now.length != clip.length) t.changed (ref, "len", notation::printTicks (clip.length), notation::printTicks (now.length));
    if (now.start != start || now.end() != end) t.notice (ref.toString() + " stops where its file does, from " + printAt (t.project, now.start) + " to " + printAt (t.project, now.end()));
}
}

Result<Ok> ClipCopy::run (Transaction& t, const Args& a)
{
    const auto found = clipsFor (t, a.clips);
    if (! found) return found.error();

    const auto first = firstStart (*found), target = t.project.toTicks (a.to);
    Ticks end = 0;
    for (auto& c : *found) end = std::max (end, c.end());

    for (int i = 0; i < a.times; ++i)
        for (auto& c : *found)
            if (const auto ref = clips::copy (t.project, c, target + c.start - first + i * (end - first)))
                t.added (*ref);

    return Ok {};
}

Result<Ok> ClipMove::run (Transaction& t, const Args& a)
{
    auto found = clipsFor (t, a.clips);
    if (! found) return found.error();
    const auto distance = t.project.toTicks (a.to) - firstStart (*found);

    if (a.track)
    {
        auto* track = dynamic_cast<te::AudioTrack*> (t.project.track (a.track->number));
        if (track == nullptr) return Error { Ref (*a.track).toString() + " is not a track that can hold audio" };

        for (auto& c : *found)
        {
            if (c.audio == nullptr) return Error { Ref { Kind::clip, c.number }.toString() + " is a note clip; its pattern belongs to its track" };
            if (c.audio->getClipTrack() == track) continue;
            const auto before = Ref { Kind::track, Project::numberOf (c.audio->getClipTrack()->state) }.toString();
            c.audio->moveTo (*track);
            t.changed ({ Kind::clip, c.number }, "track", before, Ref (*a.track).toString());
        }

        found = clipsFor (t, a.clips);          // the engine may have made new objects
        if (! found) return found.error();
    }

    for (auto& c : *found)
    {
        clips::move (t.project, c, c.start + distance);
        t.changed ({ Kind::clip, c.number }, "start", printAt (t.project, c.start), printAt (t.project, c.start + distance));
    }

    return Ok {};
}

Result<Ok> ClipTrim::run (Transaction& t, const Args& a)
{
    const auto clip = clips::find (t.project, a.clip.number);
    if (clip.number == 0) return missing (a.clip);
    if (! a.start && ! a.end) return Error { "needs start or end" };

    const auto start = a.start ? t.project.toTicks (*a.start) : clip.start;
    const auto end = a.end ? t.project.toTicks (*a.end) : clip.end();
    if (end <= start) return Error { "the end must be after the start" };
    trim (t, clip, start, end);
    return Ok {};
}

Result<ClipRef> ClipSplit::run (Transaction& t, const Args& a)
{
    const auto clip = clips::find (t.project, a.clip.number);
    if (clip.number == 0) return missing (a.clip);
    const auto cut = t.project.toTicks (a.at);
    if (cut <= clip.start || cut >= clip.end()) return Error { "the cut is outside " + Ref (a.clip).toString() };

    const auto second = clips::copy (t.project, clip, clip.start);
    if (! second) return Error { "the clip has no track to play on" };
    clips::trim (t.project, clips::find (t.project, second->number), cut, clip.end());
    trim (t, clip, clip.start, cut);

    // Sound that goes on across the cut mustn't fade there.
    if (clip.audio != nullptr)
    {
        clip.audio->setFadeOut ({});
        clips::find (t.project, second->number).audio->setFadeIn ({});
    }
    else
    {
        const auto cutOff = clips::find (t.project, second->number).notes;
        patterns::sharesChances (t.project, cutOff, clip.notes);
        if (a.own) givePattern (t, { cutOff }, patterns::duplicate (t.project, cutOff.pattern));
    }

    t.added (*second);
    return ClipRef { second->number };
}

Result<PatternRef> ClipUnique::run (Transaction& t, const Args& a)
{
    const auto found = clipsFor (t, a.clips);
    if (! found) return found.error();

    for (auto& c : *found)
    {
        if (c.audio != nullptr) return Error { Ref { Kind::clip, c.number }.toString() + " is an audio clip, which shares nothing with others" };
        if (c.notes.pattern != found->front().notes.pattern) return Error { "the clips use different patterns; call this once for each pattern" };
    }

    std::vector<patterns::Placement> places;
    for (auto& c : *found) places.push_back (c.notes);
    return givePattern (t, places, patterns::duplicate (t.project, places.front().pattern));
}

Result<Ok> ClipDelete::run (Transaction& t, const Args& a)
{
    const auto found = clipsFor (t, a.clips);
    if (! found) return found.error();

    for (auto& c : *found)
    {
        t.removed ({ Kind::clip, c.number });
        clips::remove (t.project, c);
    }

    return Ok {};
}

Result<Ok> TakeFile::run (Transaction& t, const Args& a)
{
    const auto clip = clips::find (t.project, a.clip.number);
    if (clip.audio == nullptr) return Error { Ref (a.clip).toString() + " is no audio clip" };
    if (a.take > takes::choiceOf (t.project, clip).count) return Error { Ref (a.clip).toString() + " has no take " + std::to_string (a.take) };

    const auto file = readFilePath (t, a.file);
    if (! file) return file.error();
    if (const auto info = audioclips::examine (t.project.edit().engine, *file); ! info) return info.error();
    takes::setFile (t.project, *clip.audio, a.take, *file);
    t.changed (a.clip, "takes");
    return Ok {};
}

//==============================================================================
void addClipCommands (Registry& r)
{
    r.add<ClipCopy>();
    r.add<ClipMove>();
    r.add<ClipTrim>();
    r.add<ClipSplit>();
    r.add<ClipUnique>();
    r.add<ClipDelete>();
    r.add<TakeFile>();

    r.add (textProperty (Kind::clip, "start", "Position in the song, bar[.beat]",
        [] (const Project& p, Ref ref) { return printAt (p, clips::find (p, ref.number).start); },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto position = notation::parsePosition (text);
            if (! position) return position.error();
            clips::move (t.project, clips::find (t.project, ref.number), t.project.toTicks (*position));
            return Ok {};
        }));

    r.add (textProperty (Kind::clip, "len", "Length in beats. Notes loop when it is longer than their pattern, audio when loop is on",
        [] (const Project& p, Ref ref) { return notation::printTicks (clips::find (p, ref.number).length); },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto length = ValueType<Beats>::read ({ script::Expression::Type::word, text, {} }, { t.project, {} }, Unit::beats);
            if (! length) return length.error();
            const auto clip = clips::find (t.project, ref.number);
            const auto wanted = length->from (t.project.bars(), clip.start);
            clips::trim (t.project, clip, clip.start, clip.start + wanted);
            if (clips::find (t.project, ref.number).length < wanted) t.notice (ref.toString() + " stops where its file does");
            return Ok {};
        }));

    r.add (toggleProperty (Kind::clip, "mute", "Silence the clip",
        [] (const Project& p, Ref ref) { return clips::find (p, ref.number).mute; },
        [] (Transaction& t, Ref ref, bool mute) { clips::setMute (t.project, clips::find (t.project, ref.number), mute); }));

    r.add (textProperty (Kind::clip, "take", "Which recording of this place it plays, from 1. The others stay as they are",
        [] (const Project& p, Ref ref) { return std::to_string (takes::choiceOf (p, clips::find (p, ref.number)).chosen); },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            int number = 0;
            if (const auto [end, problem] = std::from_chars (text.data(), text.data() + text.size(), number); problem != std::errc() || end != text.data() + text.size())
                return Error { "'" + text + "' is no take; write a number, e.g. 2" };

            const auto before = clips::find (t.project, ref.number);
            if (const auto chosen = takes::choose (t.project, before, number); ! chosen) return chosen.error();
            const auto now = clips::find (t.project, ref.number);
            if (now.start != before.start || now.length != before.length) t.notice (ref.toString() + " goes from " + printAt (t.project, now.start) + " to " + printAt (t.project, now.end()) + " with this take");
            return Ok {};
        }));
}
}
