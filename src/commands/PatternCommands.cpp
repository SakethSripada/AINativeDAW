#include "PatternCommands.h"
#include "base/Text.h"
#include "commands/Properties.h"
#include "model/Patterns.h"

namespace daw::commands
{
namespace
{
using notation::Ticks;

juce::String toJuce (const std::string& s)      { return juce::String (juce::CharPointer_UTF8 (s.c_str())); }

Error missing (Ref ref)                         { return { "there is no " + ref.toString() }; }

Result<juce::ValueTree> patternFor (const Transaction& t, PatternRef ref)
{
    if (auto pattern = patterns::find (t.project, ref.number); pattern.isValid()) return pattern;
    return missing (ref);
}

Result<std::vector<patterns::Placement>> clipsFor (const Transaction& t, const std::vector<ClipRef>& refs)
{
    std::vector<int> numbers;
    for (auto ref : refs) numbers.push_back (ref.number);
    auto clips = patterns::findPlacements (t.project, numbers);

    for (std::size_t i = 0; i < clips.size(); ++i)
        if (clips[i].clips.empty())
            return missing (refs[i]);

    return clips;
}

Ticks lengthOf (const juce::ValueTree& pattern)     { return (juce::int64) pattern[ids::length]; }

juce::String unusedName (const Project& project, const juce::String& stem)
{
    juce::StringArray names;
    for (auto& p : patterns::all (project)) names.add (p[ids::name].toString());
    if (! names.contains (stem)) return stem;
    int suffix = 2;
    while (names.contains (stem + " " + juce::String (suffix))) ++suffix;
    return stem + " " + juce::String (suffix);
}

Result<juce::ValueTree> addPattern (Transaction& t, TrackRef trackRef, std::optional<Beats> length,
                                    const std::optional<Notes>& notes, const std::optional<std::string>& name)
{
    auto* track = t.project.track (trackRef.number);
    if (track == nullptr) return missing (trackRef);
    if (Project::channelsOf (*track).empty()) return Error { Ref (trackRef).toString() + " is a group with no tracks; add a track to it first" };

    const auto bar = t.project.ticksPerBar();
    auto pattern = patterns::create (t.project, *track, name ? toJuce (*name) : unusedName (t.project, track->getName()), bar);
    Ticks end = bar;

    if (notes)
    {
        const auto parsed = readNotes (t.project, pattern, *notes);
        if (! parsed) return parsed.error();

        for (auto& [channel, list] : *parsed)
        {
            patterns::setNotes (t.project, pattern, channel, list);
            for (auto& n : list) end = std::max (end, n.start + 1);
        }

        // "1 3 | -" means two bars, although the second is empty.
        const auto bars = notation::countBars (notes->text);
        end = std::max (end, bars * bar);
    }

    const auto wanted = length ? length->ticks : (end + bar - 1) / bar * bar;
    if (wanted != lengthOf (pattern)) patterns::setLength (t.project, pattern, wanted);
    t.added ({ Kind::pattern, Project::numberOf (pattern) });
    return pattern;
}

Result<ClipRef> placePattern (Transaction& t, const juce::ValueTree& pattern, notation::Position at, std::optional<Beats> length, Ticks offset = 0)
{
    const auto ref = patterns::place (t.project, pattern, t.project.toTicks (at), length ? length->ticks : lengthOf (pattern), offset);
    if (! ref) return Error { "the pattern has no tracks to play on" };
    t.added (*ref);
    return ClipRef { ref->number };
}
}

//==============================================================================
notation::NotesContext notesContext (const Project& project, const juce::ValueTree& pattern, const std::vector<notation::Lane>& lanes)
{
    notation::NotesContext context;
    context.lanes = lanes;
    context.ticksPerBar = project.ticksPerBar();
    context.defaultChannel = -1;

    // Notes of a plain track don't need its name in front of them.
    if (auto* owner = patterns::ownerOf (project, pattern); owner != nullptr && ! Project::isGroup (*owner))
    {
        context.defaultChannel = Project::numberOf (owner->state);
        context.defaultPitch = Project::rootPitch (*owner);
    }

    return context;
}

Result<notation::ChannelNotes> readNotes (const Project& project, const juce::ValueTree& pattern, const Notes& notes)
{
    if (notes.values)
    {
        auto values = *notes.values;
        for (auto& [channel, list] : values) std::sort (list.begin(), list.end());
        return values;
    }

    const auto& text = notes.text;
    const auto lanes = patterns::lanesOf (project, pattern);
    auto parsed = notation::parseNotes (text, notesContext (project, pattern, lanes));

    if (parsed && parsed->count (-1) > 0)
    {
        std::string names;
        for (auto& lane : lanes) names += (names.empty() ? "" : ", ") + quoteUnlessWord (lane.name);
        return Error { "a group's notes need a track name in front of each line, e.g. " + quoteUnlessWord (lanes.front().name) + ": 1 3. Tracks here: " + names };
    }

    return parsed;
}

Result<PatternRef> PatternAdd::run (Transaction& t, const Args& a)
{
    const auto pattern = addPattern (t, a.track, a.len, a.notes, a.name);
    if (! pattern) return pattern.error();
    return PatternRef { Project::numberOf (*pattern) };
}

Result<PatternRef> PatternCopy::run (Transaction& t, const Args& a)
{
    const auto source = patternFor (t, a.pattern);
    if (! source) return source.error();
    auto copy = patterns::duplicate (t.project, *source);
    if (a.name) copy.setProperty (ids::name, toJuce (*a.name), &t.project.undo());
    const PatternRef ref { Project::numberOf (copy) };
    t.added (ref);
    return ref;
}

Result<Ok> PatternDelete::run (Transaction& t, const Args& a)
{
    for (auto ref : a.patterns)
    {
        const auto pattern = patternFor (t, ref);
        if (! pattern) return pattern.error();
        for (auto& clip : patterns::placements (t.project, ref.number)) t.removed ({ Kind::clip, clip.number });
        t.removed (ref);
        patterns::remove (t.project, *pattern);
    }

    return Ok {};
}

Result<ClipRef> ClipAdd::run (Transaction& t, const Args& a)
{
    // Without notes the pattern takes the clip's length, ready to be filled in.
    const auto pattern = addPattern (t, a.track, a.notes ? std::nullopt : a.len, a.notes, a.name);
    if (! pattern) return pattern.error();
    return placePattern (t, *pattern, a.at, a.len);
}

Result<ClipRef> ClipPlace::run (Transaction& t, const Args& a)
{
    const auto pattern = patternFor (t, a.pattern);
    if (! pattern) return pattern.error();
    return placePattern (t, *pattern, a.at, a.len, a.offset ? a.offset->ticks % lengthOf (*pattern) : 0);
}

Result<Ok> ClipCopy::run (Transaction& t, const Args& a)
{
    const auto clips = clipsFor (t, a.clips);
    if (! clips) return clips.error();

    Ticks first = clips->front().start, end = 0;

    for (auto& c : *clips)
    {
        first = std::min (first, c.start);
        end = std::max (end, c.start + c.length);
    }

    const auto target = t.project.toTicks (a.to);

    for (int i = 0; i < a.times; ++i)
        for (auto& c : *clips)
            if (const auto ref = patterns::place (t.project, c.pattern, target + c.start - first + i * (end - first), c.length, c.offset))
            {
                if (c.mute) patterns::setMute (t.project, *patterns::findPlacement (t.project, ref->number), true);
                t.added (*ref);
            }

    return Ok {};
}

Result<Ok> ClipMove::run (Transaction& t, const Args& a)
{
    const auto clips = clipsFor (t, a.clips);
    if (! clips) return clips.error();
    const auto first = std::min_element (clips->begin(), clips->end(), [] (auto& x, auto& y) { return x.start < y.start; })->start;
    const auto distance = t.project.toTicks (a.to) - first;

    for (auto& c : *clips)
    {
        patterns::setPosition (t.project, c, c.start + distance, c.length, c.offset);
        t.changed ({ Kind::clip, c.number }, "start", notation::printPosition (t.project.toPosition (c.start)),
                   notation::printPosition (t.project.toPosition (c.start + distance)));
    }

    return Ok {};
}

Result<Ok> ClipTrim::run (Transaction& t, const Args& a)
{
    const auto clip = patterns::findPlacement (t.project, a.clip.number);
    if (! clip) return missing (a.clip);
    if (! a.start && ! a.end) return Error { "needs start or end" };

    const auto start = a.start ? t.project.toTicks (*a.start) : clip->start;
    const auto end = a.end ? t.project.toTicks (*a.end) : clip->start + clip->length;
    if (end <= start) return Error { "the end must be after the start" };

    // Going back past the first pass of the pattern reveals the end of the pass before it.
    const auto pass = lengthOf (clip->pattern);
    const auto offset = ((clip->offset + start - clip->start) % pass + pass) % pass;
    patterns::setPosition (t.project, *clip, start, end - start, offset);

    if (start != clip->start)
        t.changed (a.clip, "start", notation::printPosition (t.project.toPosition (clip->start)), notation::printPosition (t.project.toPosition (start)));
    if (end - start != clip->length)
        t.changed (a.clip, "len", notation::printTicks (clip->length), notation::printTicks (end - start));

    return Ok {};
}

Result<ClipRef> ClipSplit::run (Transaction& t, const Args& a)
{
    const auto clip = patterns::findPlacement (t.project, a.clip.number);
    if (! clip) return missing (a.clip);
    const auto cut = t.project.toTicks (a.at) - clip->start;
    if (cut <= 0 || cut >= clip->length) return Error { "the cut is outside " + Ref (a.clip).toString() };

    const auto offset = (clip->offset + cut) % lengthOf (clip->pattern);
    const auto second = patterns::place (t.project, clip->pattern, clip->start + cut, clip->length - cut, offset);
    if (! second) return Error { "the pattern has no tracks to play on" };
    if (clip->mute) patterns::setMute (t.project, *patterns::findPlacement (t.project, second->number), true);

    patterns::setPosition (t.project, *clip, clip->start, cut, clip->offset);
    t.changed (a.clip, "len", notation::printTicks (clip->length), notation::printTicks (cut));
    t.added (*second);
    return ClipRef { second->number };
}

Result<PatternRef> ClipUnique::run (Transaction& t, const Args& a)
{
    const auto clips = clipsFor (t, a.clips);
    if (! clips) return clips.error();

    for (auto& c : *clips)
        if (c.pattern != clips->front().pattern)
            return Error { "the clips use different patterns; call this once for each pattern" };

    auto copy = patterns::duplicate (t.project, clips->front().pattern);
    const PatternRef ref { Project::numberOf (copy) };
    t.added (ref);

    for (auto& c : *clips)
    {
        patterns::setPattern (t.project, c, copy);
        t.changed ({ Kind::clip, c.number }, "pattern", Ref { Kind::pattern, Project::numberOf (c.pattern) }.toString(), Ref (ref).toString());
    }

    return ref;
}

Result<Ok> ClipDelete::run (Transaction& t, const Args& a)
{
    const auto clips = clipsFor (t, a.clips);
    if (! clips) return clips.error();

    for (auto& c : *clips)
    {
        t.removed ({ Kind::clip, c.number });
        patterns::removePlacement (t.project, c);
    }

    return Ok {};
}

//==============================================================================
void addPatternCommands (Registry& r)
{
    r.add<PatternAdd>();
    r.add<PatternCopy>();
    r.add<PatternDelete>();
    r.add<ClipAdd>();
    r.add<ClipPlace>();
    r.add<ClipCopy>();
    r.add<ClipMove>();
    r.add<ClipTrim>();
    r.add<ClipSplit>();
    r.add<ClipUnique>();
    r.add<ClipDelete>();

    r.add (textProperty (Kind::pattern, "name", "Name of the pattern",
        [] (const Project& p, Ref ref) { return p.nameOf (ref); },
        [] (Transaction& t, Ref ref, const std::string& name) -> Status
        {
            patterns::find (t.project, ref.number).setProperty (ids::name, toJuce (name), &t.project.undo());
            return Ok {};
        }));

    const auto readLength = [] (Transaction& t, const std::string& text)
    {
        return ValueType<Beats>::read ({ script::Expression::Type::word, text, {} }, { t.project, {} }, Unit::beats);
    };

    r.add (textProperty (Kind::pattern, "len", "Length in beats; notes past the end stay but don't play",
        [] (const Project& p, Ref ref) { return notation::printTicks (lengthOf (patterns::find (p, ref.number))); },
        [readLength] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto length = readLength (t, text);
            if (! length) return length.error();
            patterns::setLength (t.project, patterns::find (t.project, ref.number), length->ticks);
            return Ok {};
        }));

    r.add (textProperty (Kind::clip, "start", "Position in the song, bar[.beat]",
        [] (const Project& p, Ref ref) { return notation::printPosition (p.toPosition (patterns::findPlacement (p, ref.number)->start)); },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto position = notation::parsePosition (text);
            if (! position) return position.error();
            const auto c = *patterns::findPlacement (t.project, ref.number);
            patterns::setPosition (t.project, c, t.project.toTicks (*position), c.length, c.offset);
            return Ok {};
        }));

    r.add (textProperty (Kind::clip, "len", "Length in beats; longer than the pattern loops it",
        [] (const Project& p, Ref ref) { return notation::printTicks (patterns::findPlacement (p, ref.number)->length); },
        [readLength] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto length = readLength (t, text);
            if (! length) return length.error();
            const auto c = *patterns::findPlacement (t.project, ref.number);
            patterns::setPosition (t.project, c, c.start, length->ticks, c.offset);
            return Ok {};
        }));

    r.add (toggleProperty (Kind::clip, "mute", "Silence the clip",
        [] (const Project& p, Ref ref) { return patterns::findPlacement (p, ref.number)->mute; },
        [] (Transaction& t, Ref ref, bool mute) { patterns::setMute (t.project, *patterns::findPlacement (t.project, ref.number), mute); }));
}
}
