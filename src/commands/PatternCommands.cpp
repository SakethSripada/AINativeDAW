#include "PatternCommands.h"
#include "base/Text.h"
#include "commands/DrumLanes.h"
#include "commands/NoteCommands.h"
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

Ticks lengthOf (const juce::ValueTree& pattern)     { return (juce::int64) pattern[ids::length]; }

/** A bar of a pattern is as long as where it plays first. */
Ticks ticksIn (const Project& project, const juce::ValueTree& pattern, const Beats& length)
{
    return length.bars > 0 ? length.bars * patterns::ticksPerBar (project, pattern) : length.ticks;
}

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
                                    const std::optional<Notes>& notes, const std::optional<std::string>& name, Ticks start = 0)
{
    auto* track = t.project.track (trackRef.number);
    if (track == nullptr) return missing (trackRef);
    if (Project::channelsOf (*track).empty()) return Error { Ref (trackRef).toString() + " is a group with no tracks; add a track to it first" };

    const auto map = t.project.bars();
    const auto bar = map.at (start).meter.bar();
    auto pattern = patterns::create (t.project, *track, name ? toJuce (*name) : unusedName (t.project, track->getName()), bar);
    Ticks end = bar;

    if (notes)
    {
        const auto parsed = readNotes (t.project, pattern, *notes, bar);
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

    const auto wanted = length ? length->from (map, start) : (end + bar - 1) / bar * bar;
    if (wanted != lengthOf (pattern)) patterns::setLength (t.project, pattern, wanted);
    t.added ({ Kind::pattern, Project::numberOf (pattern) });
    return pattern;
}

Result<ClipRef> placePattern (Transaction& t, const juce::ValueTree& pattern, notation::Position at, std::optional<Beats> length, const std::optional<std::string>& over, Ticks offset = 0)
{
    const auto map = t.project.bars();
    const auto start = map.toTicks (at);
    const auto ref = patterns::place (t.project, pattern, start, length ? length->from (map, start) : lengthOf (pattern), offset);
    if (! ref) return Error { "the pattern has no tracks to play on" };
    t.added (*ref);
    if (auto status = settleOver (t, { { ref->number } }, over); ! status) return status.error();
    return ClipRef { ref->number };
}
}

//==============================================================================
notation::NotesContext notesContext (const Project& project, const juce::ValueTree& pattern, const std::vector<notation::Lane>& lanes)
{
    notation::NotesContext context;
    context.lanes = lanes;
    context.ticksPerBar = patterns::ticksPerBar (project, pattern);
    context.defaultChannel = -1;

    // Notes of a plain track don't need its name in front of them.
    if (auto* owner = patterns::ownerOf (project, pattern); owner != nullptr && ! Project::isGroup (*owner))
    {
        context.defaultChannel = Project::numberOf (owner->state);
        context.defaultPitch = Project::rootPitch (*owner);
    }

    return context;
}

Result<notation::ChannelNotes> readNotes (const Project& project, const juce::ValueTree& pattern, const Notes& notes, std::optional<Ticks> ticksPerBar)
{
    if (notes.values)
    {
        auto values = *notes.values;
        for (auto& [channel, list] : values) std::sort (list.begin(), list.end());
        return values;
    }

    const auto& text = notes.text;
    const auto lanes = lanesFor (project, pattern);
    auto context = notesContext (project, pattern, lanes);
    if (ticksPerBar) context.ticksPerBar = *ticksPerBar;
    auto parsed = notation::parseNotes (text, context);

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

Result<Ok> PatternRepeat::run (Transaction& t, const Args& a)
{
    const auto pattern = editablePattern (t, a.pattern);
    if (! pattern) return pattern.error();
    const Ref ref { Kind::pattern, Project::numberOf (*pattern) };
    const auto before = lengthOf (*pattern), length = ticksIn (t.project, *pattern, a.to);
    if (length <= before) return Error { ref.toString() + " is " + notation::printTicks (before) + " beats long already; pattern.repeat makes it longer, " + ref.toString() + ".len = ... shorter" };

    // The rounds only fall as before if whole ones fit, or no clip gets to the end of the new length.
    for (auto& c : patterns::placements (t.project, ref.number))
        if (length % before != 0 && c.offset + c.length > length)
            t.notice (Ref { Kind::clip, c.number }.toString() + " now repeats after " + notation::printTicks (length) + " beats and sounds different from there; " + notation::printTicks ((length / before + 1) * before) + " would keep it");

    patterns::repeatTo (t.project, *pattern, length);
    t.changed (ref, "len", notation::printTicks (before), notation::printTicks (length));
    return Ok {};
}

Result<ClipRef> ClipAdd::run (Transaction& t, const Args& a)
{
    // Without notes the pattern takes the clip's length, ready to be filled in.
    const auto pattern = addPattern (t, a.track, a.loop || a.notes ? a.loop : a.len, a.notes, a.name, t.project.toTicks (a.at));
    if (! pattern) return pattern.error();

    if (a.loop)
        for (auto& [channel, notes] : patterns::notesIn (t.project, *pattern))
            if (! notes.empty() && notes.back().start >= lengthOf (*pattern))
                return Error { "the notes go on for longer than loop=" + notation::printTicks (lengthOf (*pattern)) + ", and those past it would never play" };

    return placePattern (t, *pattern, a.at, a.len, a.over);
}

Result<ClipRef> ClipPlace::run (Transaction& t, const Args& a)
{
    const auto pattern = patternFor (t, a.pattern);
    if (! pattern) return pattern.error();
    return placePattern (t, *pattern, a.at, a.len, a.over, a.offset ? a.offset->ticks % lengthOf (*pattern) : 0);
}

void renamePatternsWith (Transaction& t, const te::Track& track, const std::string& before, const std::string& now)
{
    const auto old = toJuce (before);
    if (old.isEmpty() || before == now) return;

    for (auto pattern : patterns::all (t.project))
    {
        const auto name = pattern[ids::name].toString();
        const auto number = name.fromFirstOccurrenceOf (old + " ", false, false);
        const bool isNamedLikeIt = name == old || (name.startsWith (old + " ") && number.isNotEmpty() && number.containsOnly ("0123456789"));
        if (! isNamedLikeIt || patterns::ownerOf (t.project, pattern) != &track) continue;
        const auto next = unusedName (t.project, toJuce (now));
        pattern.setProperty (ids::name, next, &t.project.undo());
        t.changed ({ Kind::pattern, Project::numberOf (pattern) }, "name", name.toStdString(), next.toStdString());
    }
}

//==============================================================================
void addPatternCommands (Registry& r)
{
    r.add<PatternAdd>();
    r.add<PatternCopy>();
    r.add<PatternDelete>();
    r.add<PatternRepeat>();
    r.add<ClipAdd>();
    r.add<ClipPlace>();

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

    r.add (textProperty (Kind::pattern, "len", "Length in beats. Notes past the end stay but don't play; pattern.repeat fills a longer one",
        [] (const Project& p, Ref ref) { return notation::printTicks (lengthOf (patterns::find (p, ref.number))); },
        [readLength] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto length = readLength (t, text);
            if (! length) return length.error();
            const auto pattern = patterns::find (t.project, ref.number);
            patterns::setLength (t.project, pattern, ticksIn (t.project, pattern, *length));
            return Ok {};
        }));
}
}
