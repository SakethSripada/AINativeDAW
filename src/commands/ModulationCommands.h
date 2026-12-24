#pragma once

#include "commands/Registry.h"
#include "modulation/Modulator.h"

namespace daw::commands
{
struct ModAdd
{
    static constexpr std::string_view id = "mod.add";
    static constexpr std::string_view doc = "Add something that moves other values: an LFO, steps, an envelope, a follower, random values, notes or a macro. help('modulators') lists them.";
    static constexpr std::string_view example = "t = track.add('Bass'); m = mod.add(t, lfo); m.length = 1/8";

    struct Args { ChannelRef on; std::string type; std::optional<std::string> name; };
    using Out = ModulatorRef;

    static constexpr auto args = std::tuple {
        arg ("on",   &Args::on,   "Track, group or master it belongs to"),
        arg ("type", &Args::type, "lfo, steps, envelope, follower, random, notes or macro"),
        arg ("name", &Args::name, "Name to show; otherwise that of its type")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ModRoute
{
    static constexpr std::string_view id = "mod.route";
    static constexpr std::string_view doc = "Let a modulator move a value that can be automated, on any track. Doing it again changes how far.";
    static constexpr std::string_view example = "t = track.add('Bass'); f = device.add(t, 'filter'); m = mod.add(t, lfo); mod.route(m, f.cutoff, 40%)";

    struct Args { ModulatorRef modulator; PropertyRef target; std::optional<double> amount; std::optional<std::string> to; double curve = 0; double from = 0; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("modulator", &Args::modulator, "What moves it"),
        arg ("target", &Args::target, "What to move, such as d2.cutoff, t1.vol or m2.length"),
        arg ("amount", &Args::amount, "How far, as a share of the whole knob; below 0 moves the other way").range (-100, 100, Unit::percent),
        arg ("to",     &Args::to,     "Instead of the amount: the value to reach from where the knob is now, such as 4kHz"),
        arg ("curve",  &Args::curve,  "Bends the way: above 0 starts slowly, below 0 starts fast").optional().range (-1, 1),
        arg ("from",   &Args::from,   "Where it starts from when the modulator is at 0, as a share of the knob from where that is: from=-10% with 30% reaches from 10% below to 30% above").optional().range (-100, 100, Unit::percent)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ModClear
{
    static constexpr std::string_view id = "mod.clear";
    static constexpr std::string_view doc = "Stop a modulator from moving one value, or all of them.";
    static constexpr std::string_view example = "t = track.add('Bass'); f = device.add(t, 'filter'); m = mod.add(t, lfo); mod.route(m, f.cutoff, 40%); mod.clear(m, f.cutoff)";

    struct Args { ModulatorRef modulator; std::optional<PropertyRef> target; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("modulator", &Args::modulator, "What moves it"),
        arg ("target",    &Args::target,    "Only this value; otherwise all")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct ModDelete
{
    static constexpr std::string_view id = "mod.delete";
    static constexpr std::string_view doc = "Delete modulators. What they moved stays where its knob is.";
    static constexpr std::string_view example = "t = track.add('Bass'); m = mod.add(t, lfo); mod.delete(m)";

    struct Args { std::vector<ModulatorRef> modulators; };
    using Out = Ok;

    static constexpr auto args = std::tuple { arg ("modulators", &Args::modulators, "Modulators to delete") };

    static Result<Out> run (Transaction&, const Args&);
};

/** The track, group or master a modulator is on. */
Ref channelOf (const Project&, const modulation::Modulator&);

using Assignment = te::AutomatableParameter::ModifierAssignment;

/** How a modulator moves a setting, or null if it doesn't. */
Assignment::Ptr assignmentOf (const te::AutomatableParameter& target, const te::Modifier&);

/** Lets a modulator that doesn't move a setting yet move it. The bend is the engine's, from -0.5 to 0.5.
    Null if the engine refuses. */
Assignment::Ptr connect (te::AutomatableParameter& target, modulation::Modulator&, float offset, float amount, float bend);

/** Something that a modulator moves, by the object and property that people know. */
struct Moved
{
    Ref ref;
    PropertyInfo property;
    Assignment::Ptr assignment;

    /** How far it goes and where it starts from, as shares of the knob in the direction of the property. */
    double amount() const;
    double from() const;
    double curve() const;                   // as mod.route has it
};

/** In the order of the tracks and devices. Looks through the whole project, so ask only after a change. */
std::vector<Moved> movedBy (const Project&, modulation::Modulator&);

/** "+40%", or "-10%..+30% curve=0.5" for one that reaches to both sides, as people know the property. */
std::string printAmount (const PropertyInfo&, const Assignment&);

/** What a modulator has besides its name: the parameters of its type, and its source, curve or values. */
std::vector<PropertyInfo> modulatorProperties (const Project&, Ref);

/** The modulator with the settings that differ from their defaults, and what it moves. */
std::string describeModulator (const Project&, Ref);

/** " moved: cutoff by m1 +40%", or nothing. */
std::string describeRoutesTo (const Project&, Ref);

/** The list for "modulation", or the settings of one type. Empty if the topic is neither. */
std::string helpForModulation (const std::string& topic);

/** Before a track goes: takes back what its modulators move on other tracks. */
void removeRoutesFrom (Transaction&, te::Track&);

void addModulationCommands (Registry&);
}
