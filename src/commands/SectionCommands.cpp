#include "SectionCommands.h"
#include "commands/Properties.h"
#include "commands/Rearrange.h"
#include "model/Clips.h"
#include "model/Sections.h"
#include "model/SongLoop.h"

namespace daw::commands
{
namespace
{
Result<sections::Section> sectionFor (const Transaction& t, SectionRef ref)
{
    if (const auto section = sections::find (t.project, ref.number)) return *section;
    return Error { "there is no " + Ref (ref).toString() };
}
}

Result<SectionRef> SectionAdd::run (Transaction& t, const Args& a)
{
    const auto ref = sections::add (t.project, a.name, t.project.toTicks (a.at));
    if (! ref) return ref.error();
    t.added (*ref);
    return SectionRef { ref->number };
}

Result<SectionRef> SectionCopy::run (Transaction& t, const Args& a)
{
    const auto section = sectionFor (t, a.section);
    if (! section) return section.error();
    const auto to = a.to ? t.project.toTicks (*a.to) : section->end;

    if (auto status = rearrange (t, { { 0, to }, { section->start, section->end, 0, true }, { to, restOfSong } }); ! status) return status.error();

    for (auto& s : sections::all (t.project))
        if (s.start == to)
        {
            if (a.name) sections::setName (t.project, s.number, *a.name);
            return SectionRef { s.number };
        }

    return Error { "the section could not be copied" };
}

Result<Ok> SectionMove::run (Transaction& t, const Args& a)
{
    const auto section = sectionFor (t, a.section);
    if (! section) return section.error();
    const auto to = t.project.toTicks (a.to);
    const Piece moved { section->start, section->end };

    if (to >= section->start && to <= section->end) return Ok {};
    if (to < section->start) return rearrange (t, { { 0, to }, moved, { to, section->start }, { section->end, restOfSong } });
    return rearrange (t, { { 0, section->start }, { section->end, to }, moved, { to, restOfSong } });
}

Result<Ok> SectionDelete::run (Transaction& t, const Args& a)
{
    for (auto ref : a.sections)
    {
        if (const auto section = sectionFor (t, ref); ! section) return section.error();
        t.removed (ref);
        sections::remove (t.project, ref.number);
    }

    return Ok {};
}

Result<Ok> TimeInsert::run (Transaction& t, const Args& a)
{
    if (a.len.ticks <= 0) return Error { "len has to be more than 0" };
    const auto at = t.project.toTicks (a.at);

    // The silence is in the meter of what comes before it.
    const auto bar = t.project.bars().at (std::max<Ticks> (0, at - 1)).meter.bar();
    const auto length = a.len.bars > 0 ? a.len.bars * bar : a.len.ticks;
    return rearrange (t, { { 0, at, length }, { at, restOfSong } });
}

Result<Ok> TimeDelete::run (Transaction& t, const Args& a)
{
    return rearrange (t, { { 0, t.project.toTicks ({ a.bars.first }) }, { t.project.toTicks ({ a.bars.end }), restOfSong } });
}

Result<Ok> SongRepeat::run (Transaction& t, const Args& a)
{
    constexpr int longest = 2000;       // bars
    const auto bars = t.project.bars();
    const auto end = songloop::songEnd (t.project), to = a.to.from (bars, 0);
    if (end == 0) return Error { "the song has no clips to repeat" };
    if (to <= end) return Error { "the song has " + std::to_string (bars.barAt (end - 1)) + " bars already; make to longer than that" };
    if (bars.barAt (to - 1) > longest) return Error { "a song can be repeated to " + std::to_string (longest) + " bars" };

    // What a recording has just behind the last bar line would be a scrap of its own after the last repeat.
    for (auto& clip : clips::all (t.project))
        if (clip.start < end && clip.end() > end)
        {
            clips::trim (t.project, clip, clip.start, end);
            t.changed ({ Kind::clip, clip.number }, "len");
        }

    std::vector<Piece> pieces { { 0, end } };
    for (auto at = end; at < to; at += end) pieces.push_back ({ 0, std::min (end, to - at), 0, true });
    pieces.push_back ({ end, restOfSong });
    return rearrange (t, pieces);
}

void addSectionCommands (Registry& r)
{
    r.add<SectionAdd>();
    r.add<SectionCopy>();
    r.add<SectionMove>();
    r.add<SectionDelete>();
    r.add<SongRepeat>();
    r.add<TimeInsert>();
    r.add<TimeDelete>();

    r.add (textProperty (Kind::section, "name", "Name of the section",
        [] (const Project& p, Ref ref) { return p.nameOf (ref); },
        [] (Transaction& t, Ref ref, const std::string& name) -> Status
        {
            sections::setName (t.project, ref.number, name);
            return Ok {};
        }));

    r.add (textProperty (Kind::section, "color", "Color as #rrggbb, or none for the usual one",
        [] (const Project& p, Ref ref) { const auto color = sections::find (p, ref.number)->color; return color.empty() ? std::string ("none") : color; },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto digits = juce::String (text.starts_with ("#") ? text.substr (1) : text);
            if (text != "none" && (digits.length() != 6 || ! digits.containsOnly ("0123456789abcdefABCDEF"))) return Error { "'" + text + "' is not a color; write #e06c4f" };
            sections::setColor (t.project, ref.number, text == "none" ? std::string() : "#" + digits.toLowerCase().toStdString());
            return Ok {};
        }));

    r.add (textProperty (Kind::section, "start", "Where it starts, bar[.beat]. Changing this moves only the name; section.move takes the clips along",
        [] (const Project& p, Ref ref) { return notation::printPosition (p.toPosition (sections::find (p, ref.number)->start)); },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            const auto position = notation::parsePosition (text);
            if (! position) return position.error();
            return sections::setStart (t.project, ref.number, t.project.toTicks (*position));
        }));
}
}
