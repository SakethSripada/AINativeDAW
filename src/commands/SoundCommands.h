#pragma once

#include "commands/Registry.h"

namespace daw::commands
{
struct SoundList
{
    static constexpr std::string_view id = "sound.list";
    static constexpr std::string_view doc = "Tell which recorded instruments are installed, for the sound setting of an instrument device.";
    static constexpr std::string_view example = "sound.list('piano')";

    struct Args { std::string words; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("words", &Args::words, "Only those that have all these words").optional() };

    static Result<Out> run (Transaction&, const Args&);
};

struct SoundImport
{
    static constexpr std::string_view id = "sound.import";
    static constexpr std::string_view doc = "Make a sound pack of a SoundFont, or one instrument of several audio files. "
                                             "Names like C#4, soft and rr2 say where a file belongs; without them its pitch is measured. "
                                             "The pack is there once the script has run, so the next one can use it. Undo doesn't delete it.";
    static constexpr std::string_view example = "sound.import(['/samples/Kalimba C4.wav', '/samples/Kalimba G4.wav'], name='Kalimba')";

    struct Args { std::vector<std::string> files; std::string name; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("files", &Args::files, "Whole path of one SF2 or SF3 file, or of audio files with one note each"),
        arg ("name",  &Args::name,  "Name for the pack; otherwise the first file's").optional()
    };

    static Result<Out> run (Transaction&, const Args&);
};

void addSoundCommands (Registry&);
}
