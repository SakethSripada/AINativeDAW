#pragma once

#include "commands/Registry.h"
#include "model/MusicalKey.h"

/** Starting from a beat, bass line, chords or melody that is there already. */
namespace daw::commands
{
struct PatternUse
{
    static constexpr std::string_view id = "pattern.use";
    static constexpr std::string_view doc = "Add a clip with a ready pattern: a beat, a fill, a bass line, chords or a melody. It follows the song's key. read(\"ready('trap')\") lists them. "
                                             "Those of one style have the same chords and fit each other. A fill takes the place of what its track plays there. An empty song takes the time signature of the pattern.";
    static constexpr std::string_view example = "pattern.use('Trap Beat', at=1, len=8bar); pattern.use('Trap Bass Line', at=1, len=8bar)";

    struct Args { std::string pattern; std::optional<notation::Position> at; std::optional<Beats> len; std::optional<TrackRef> on; };
    using Out = ClipRef;

    static constexpr auto args = std::tuple {
        arg ("pattern", &Args::pattern, "Its name, such as 'House Beat Variation'"),
        arg ("at",      &Args::at,      "Start, bar[.beat]; the first bar without it"),
        arg ("len",     &Args::len,     "Length, in which it repeats; otherwise one pass"),
        arg ("on",      &Args::on,      "Track that plays it, or a group of drums; without it a new track with a sound that suits it")
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** Notes from one key in another: the same steps of its scale, by the shortest way but not much below where they were. */
void moveToKey (std::vector<notation::Note>&, const MusicalKey& from, const MusicalKey& to);

/** The list as text. The query is what stands in ready('trap', kind=drums). */
Result<std::string> listReadyPatterns (std::string_view query);

void addReadyPatternCommands (Registry&);
}
