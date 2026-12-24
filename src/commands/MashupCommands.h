#pragma once

#include "commands/MashupPlan.h"
#include "commands/Registry.h"

/** Putting songs and loops together: in one tempo and key, on the same bars, and from one into the next. */
namespace daw::commands
{
struct MashupMake
{
    static constexpr std::string_view id = "mashup.make";
    static constexpr std::string_view doc = "Put songs or loops on tracks of their own so that they fit: finds their beats, bars and keys and chooses the tempo and key that change them least. "
                                            "A song that has clips already keeps its own. In check mode it only says what it would do.";
    static constexpr std::string_view example = "mashup.make(['/samples/song.wav', '/samples/break 120bpm.wav'])";

    struct Args { std::vector<std::string> files; std::optional<notation::Position> at; std::optional<std::string> order; std::optional<Beats> over; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("files", &Args::files, "Whole paths of the audio files"),
        arg ("at",    &Args::at,    "Bar they start on; 1 otherwise"),
        arg ("order", &Args::order, "together, or after for one after another with a handover"),
        arg ("over",  &Args::over,  "Length of each handover; 8bar otherwise")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct MashupHandOver
{
    static constexpr std::string_view id = "mashup.handOver";
    static constexpr std::string_view doc = "Go from one audio clip to another as in a DJ mix: the second comes up while the first plays, the basses change places halfway, and the first goes. "
                                            "It draws the faders of their tracks and one band of an equalizer on each.";
    static constexpr std::string_view example = "a = track.add('A'); b = track.add('B'); c = audio.add(a, '/samples/song.wav', at=1); d = audio.add(b, '/samples/song.wav', at=1); mashup.handOver(c, d, over=2bar)";

    struct Args { ClipRef from, to; std::optional<notation::Position> at; std::optional<Beats> over; std::optional<bool> bass; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("from", &Args::from, "Clip that plays first"),
        arg ("to",   &Args::to,   "Clip that takes over, on another track"),
        arg ("at",   &Args::at,   "Bar where the second one starts; otherwise so that the handover ends with the first"),
        arg ("over", &Args::over, "How long both play; 8bar otherwise"),
        arg ("bass", &Args::bass, "Off leaves the basses alone and only moves the faders")
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** What is known about files that are to be mixed, and what would become of them. */
struct MashupSource
{
    juce::File file;
    MashupPart part;
    double seconds = 0;
};

Result<MashupSource> readMashupSource (te::Engine&, const juce::File&);

/** The tempo and key that a project gives the files, as mashup.make does. */
MashupPlan planFor (const Project&, const std::vector<MashupSource>&, notation::Ticks at = 0);

/** "4% faster, 2 semitones up", or "as it is". */
std::string describeChange (const MashupPlan::Change&);

void addMashupCommands (Registry&);
}
