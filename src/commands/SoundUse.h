#pragma once

#include "commands/Registry.h"

/** Choosing what tracks play, from the catalog of everything there is. */
namespace daw::commands
{
struct SoundAdd
{
    static constexpr std::string_view id = "sound.add";
    static constexpr std::string_view doc = "Add a track that plays a sound: a preset, a recording, a built-in instrument, a plugin or a sample. Its name and color come from the kind of sound. "
                                             "read(\"sounds('warm piano', kind=keys)\") finds sounds.";
    static constexpr std::string_view example = "b = sound.add('Pure Sub'); clip.add(b, at=1, len=8bar, loop=4bar, notes='C2@1 | E2@1')";

    struct Args { std::string sound; std::optional<TrackRef> after, in; std::optional<std::string> name; };
    using Out = TrackRef;

    static constexpr auto args = std::tuple {
        arg ("sound", &Args::sound, "Its name, its id if several have that name, or the whole path of a sample"),
        arg ("after", &Args::after, "Track to put it below; for one in a group it goes below the group. Otherwise it goes last"),
        arg ("in",    &Args::in,    "Group to put it in"),
        arg ("name",  &Args::name,  "Name of the track, which then stays; otherwise it follows the sound, such as Bass or Piano 2")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct SoundUse
{
    static constexpr std::string_view id = "sound.use";
    static constexpr std::string_view doc = "Let a track play another sound. It takes the place of the track's first instrument and of what came with that one's preset. Notes stay, and so does whatever else was added; only the hits of a single drum move to its key in a kit. "
                                             "A track that nobody named is called after its new sound. Returns the instrument.";
    static constexpr std::string_view example = "b = sound.add('Glass Bell'); sound.use('Clean 808', on=b)";

    struct Args { std::string sound; TrackRef on; std::optional<DeviceRef> instead; };
    using Out = DeviceRef;

    static constexpr auto args = std::tuple {
        arg ("sound",   &Args::sound,   "Its name, its id if several have that name, or the whole path of a sample"),
        arg ("on",      &Args::on,      "Track that plays it"),
        arg ("instead", &Args::instead, "Which of the track's instruments it replaces, if there are several; the first without it")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct SoundFavorite
{
    static constexpr std::string_view id = "sound.favorite";
    static constexpr std::string_view doc = "Mark a sound, effect, plugin or audio file as a favorite of the user, or no longer. read(\"sounds(kind=favorites)\") lists them. "
                                             "They are the user's and no part of the project, so undo leaves them.";
    static constexpr std::string_view example = "sound.favorite('Glass Bell')";

    struct Args { std::string sound; bool on = true; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("sound", &Args::sound, "Its name or id, or the whole path of a file"),
        arg ("on",    &Args::on,    "off takes the mark away").optional()
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** The catalog as text. The query is what stands in sounds('warm piano', kind=keys, page=2). Of the user's favorites,
    files are only named if they may be used. */
Result<std::string> listCatalog (std::string_view query, const std::function<bool (const juce::File&)>& mayUseFile = {});

void addSoundUseCommands (Registry&);
}
