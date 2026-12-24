#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
struct MidiImport
{
    static constexpr std::string_view id = "midi.import";
    static constexpr std::string_view doc = "Read a MIDI file: a new track with a clip for each part in it, or everything onto one track. New tracks need an instrument to be heard.";
    static constexpr std::string_view example = "midi.import('/samples/verse.mid', at=5)";

    struct Args { std::string file; std::optional<notation::Position> at; std::optional<TrackRef> track; std::optional<bool> tempo; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("file",  &Args::file,  "Whole path of the MIDI file"),
        arg ("at",    &Args::at,    "Start, bar[.beat]; the start of the song without"),
        arg ("track", &Args::track, "Track that plays all of it"),
        arg ("tempo", &Args::tempo, "Take over the file's tempo and meter; without, only if the song is empty")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct MidiExport
{
    static constexpr std::string_view id = "midi.export";
    static constexpr std::string_view doc = "Write the notes of the song or of one pattern as a MIDI file, with tempo and meter.";
    static constexpr std::string_view example = "k = track.add('Kick'); clip.add(k, at=1, notes='1 3'); midi.export('/samples/beat.mid')";

    struct Args { std::string file; std::optional<NoteSource> pattern; bool played = false; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("file",    &Args::file,    "Whole path of the file to write"),
        arg ("pattern", &Args::pattern, "Pattern or clip to write; the whole song without"),
        arg ("played",  &Args::played,  "Put notes of the song where swing and grooves play them").optional()
    };

    static Result<Out> run (Transaction&, const Args&);
};

void addMidiFileCommands (Registry&);
}
