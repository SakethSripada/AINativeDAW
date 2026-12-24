#pragma once

#include "commands/Registry.h"
#include "model/SongTime.h"

namespace daw::commands
{
struct TempoSet
{
    static constexpr std::string_view id = "tempo.set";
    static constexpr std::string_view doc = "Change the tempo from a place in the song on, at once or evenly over some time. Clips stay on their beats.";
    static constexpr std::string_view example = "tempo.set(at=17, bpm=128); tempo.set(at=33, bpm=90, over=8bar)";

    struct Args { notation::Position at; double bpm; std::optional<Beats> over; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("at",   &Args::at,   "Where the change begins, bar[.beat]"),
        arg ("bpm",  &Args::bpm,  "The new tempo").range (20, 300, Unit::beatsPerMinute),
        arg ("over", &Args::over, "How long it takes to get there, e.g. 8bar; otherwise at once")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct TempoClear
{
    static constexpr std::string_view id = "tempo.clear";
    static constexpr std::string_view doc = "Remove tempo changes; the tempo before them goes on. The one at the start of the song stays.";
    static constexpr std::string_view example = "tempo.set(at=17, bpm=128); tempo.clear(bars=17..33)";

    struct Args { std::optional<BarRange> bars; std::optional<notation::Position> at; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("bars", &Args::bars, "17, or 17..33; otherwise all"),
        arg ("at",   &Args::at,   "Only the one at this position")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct MeterSet
{
    static constexpr std::string_view id = "meter.set";
    static constexpr std::string_view doc = "Change the time signature from a bar on. Clips stay where they are; only the bar lines move.";
    static constexpr std::string_view example = "meter.set(at=9, meter='3/4')";

    struct Args { notation::Position at; std::string meter; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("at",    &Args::at,    "The first bar of it"),
        arg ("meter", &Args::meter, "4/4, 3/4, 6/8")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct MeterClear
{
    static constexpr std::string_view id = "meter.clear";
    static constexpr std::string_view doc = "Remove changes of the time signature. The one at the start of the song stays.";
    static constexpr std::string_view example = "meter.set(at=9, meter='3/4'); meter.clear(bars=9)";

    struct Args { std::optional<BarRange> bars; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("bars", &Args::bars, "9, or 9..17; otherwise all") };

    static Result<Out> run (Transaction&, const Args&);
};

/** "tempo: 1=120 33..41=128 | meter: 1=4/4 9=3/4". Nothing if the song keeps to one of each,
    unless it was asked for. */
std::string describeSongTime (const Project&, bool isAskedFor = false);

/** Says which tempo changes between two times are about to go, if there are any. */
void noticeRemoved (Transaction&, const std::vector<songtime::TempoChange>&, notation::Ticks from, notation::Ticks end);

void addSongCommands (Registry&);
}
