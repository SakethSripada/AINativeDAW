#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
struct SectionAdd
{
    static constexpr std::string_view id = "section.add";
    static constexpr std::string_view doc = "Name the part of the song that starts here. It lasts until the next section.";
    static constexpr std::string_view example = "section.add('Intro', at=1); section.add('Hook', at=5)";

    struct Args { std::string name; notation::Position at; };
    using Out = SectionRef;

    static constexpr auto args = std::tuple {
        arg ("name", &Args::name, "Name, such as Hook"),
        arg ("at",   &Args::at,   "Start, bar[.beat]")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct SectionCopy
{
    static constexpr std::string_view id = "section.copy";
    static constexpr std::string_view doc = "Put a copy of a section elsewhere, with its clips and automation. What is there now moves back to make room. Copied clips share their patterns.";
    static constexpr std::string_view example = "k = track.add('Kick'); clip.add(k, at=1, len=4bar, notes='1 3'); s = section.add('Hook', at=1); section.copy(s, to=5, name='Hook 2')";

    struct Args { SectionRef section; std::optional<notation::Position> to; std::optional<std::string> name; };
    using Out = SectionRef;

    static constexpr auto args = std::tuple {
        arg ("section", &Args::section, "Section to copy"),
        arg ("to",      &Args::to,      "Where the copy starts; otherwise right behind the section"),
        arg ("name",    &Args::name,    "Name of the copy")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct SectionMove
{
    static constexpr std::string_view id = "section.move";
    static constexpr std::string_view doc = "Move a section with its clips and automation in front of what starts at a position, and close the gap it leaves.";
    static constexpr std::string_view example = "k = track.add('Kick'); clip.add(k, at=1, len=8bar, notes='1 3'); section.add('Verse', at=1); h = section.add('Hook', at=5); section.move(h, to=1)";

    struct Args { SectionRef section; notation::Position to; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("section", &Args::section, "Section to move"),
        arg ("to",      &Args::to,      "Position in the song as it is now")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct SectionDelete
{
    static constexpr std::string_view id = "section.delete";
    static constexpr std::string_view doc = "Remove the names of sections. Their clips stay; time.delete removes those.";
    static constexpr std::string_view example = "s = section.add('Intro', at=1); section.delete(s)";

    struct Args { std::vector<SectionRef> sections; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("sections", &Args::sections, "Sections to remove") };

    static Result<Out> run (Transaction&, const Args&);
};

struct SongRepeat
{
    static constexpr std::string_view id = "song.repeat";
    static constexpr std::string_view doc = "Repeat the whole song behind itself until it has this length. Note clips stay linked to the first ones.";
    static constexpr std::string_view example = "k = track.add('Kick'); clip.add(k, at=1, len=8bar, notes='1 2 3 4'); song.repeat(to=32bar)";

    struct Args { Beats to; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("to", &Args::to, "Length of the song afterwards, e.g. 32bar") };

    static Result<Out> run (Transaction&, const Args&);
};

struct TimeInsert
{
    static constexpr std::string_view id = "time.insert";
    static constexpr std::string_view doc = "Insert silence into the whole song. Clips that play across the position are cut there.";
    static constexpr std::string_view example = "k = track.add('Kick'); clip.add(k, at=1, len=4bar, notes='1 3'); time.insert(at=3, len=2bar)";

    struct Args { notation::Position at; Beats len; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("at",  &Args::at,  "Where, bar[.beat]"),
        arg ("len", &Args::len, "How much: 4bar, 2")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct TimeDelete
{
    static constexpr std::string_view id = "time.delete";
    static constexpr std::string_view doc = "Take bars out of the whole song and close the gap.";
    static constexpr std::string_view example = "k = track.add('Kick'); clip.add(k, at=1, len=4bar, notes='1 3'); time.delete(bars=2..4)";

    struct Args { BarRange bars; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("bars", &Args::bars, "3, or 3..5 for bars 3 and 4") };

    static Result<Out> run (Transaction&, const Args&);
};

void addSectionCommands (Registry&);
}
