#pragma once

#include "commands/Registry.h"
#include "model/ControlLinks.h"

/** Which knob of a MIDI controller moves what. */
namespace daw::commands
{
struct KnobConnect
{
    static constexpr std::string_view id = "knob.connect";
    static constexpr std::string_view doc = "Let a knob or fader of a MIDI controller move a value of a track, device, macro or the master. "
                                            "everywhere=on is for all projects: the knob then moves the same thing on whichever track is being worked on.";
    static constexpr std::string_view example = "k = track.add('Kick'); f = device.add(k, 'filter'); knob.connect(f.cutoff, cc=74)";

    struct Args { PropertyRef value; int cc; std::optional<int> channel; std::optional<bool> everywhere; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("value",      &Args::value,      "What to move: d2.cutoff, t1.vol"),
        arg ("cc",         &Args::cc,         "Number of the controller that the knob sends").range (0, 127),
        arg ("channel",    &Args::channel,    "MIDI channel; any otherwise").range (1, 16),
        arg ("everywhere", &Args::everywhere, "On keeps it for all projects")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct KnobDisconnect
{
    static constexpr std::string_view id = "knob.disconnect";
    static constexpr std::string_view doc = "Take a value away from its knob. read('knobs') lists them.";
    static constexpr std::string_view example = "k = track.add('Kick'); knob.connect(k.vol, cc=7); knob.disconnect(k.vol)";

    struct Args { PropertyRef value; std::optional<bool> everywhere; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("value",      &Args::value,      "What it moves: d2.cutoff, t1.vol"),
        arg ("everywhere", &Args::everywhere, "On for the knob it has in all projects")
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** What a value is called in a link for all projects, or an error if no other project could have it. */
Result<std::string> generalNameOf (const Project&, Ref, const std::string& property);

/** What such a link stands for on a track, or nothing if there is no such thing. */
std::optional<PropertyRef> findGeneral (const Project&, const std::string& what, Ref channel);

/** One link in each line, those for all projects last. */
std::string describeKnobs (const Project&);

void addControllerCommands (Registry&);
}
