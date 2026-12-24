#pragma once

#include "commands/Registry.h"
#include "notation/Curve.h"

namespace daw::commands
{
struct AutomationSet
{
    static constexpr std::string_view id = "automation.set";
    static constexpr std::string_view doc = "Draw how a value changes over the song. help('automation') explains the notation.";
    static constexpr std::string_view example = "k = track.add('Kick'); f = device.add(k, 'filter'); automation.set(f.cutoff, '1=200Hz 5=8kHz 9=1kHz')";

    struct Args { PropertyRef value; std::string curve; std::optional<BarRange> bars; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("value", &Args::value, "What to change: d2.cutoff, t1.vol"),
        arg ("curve", &Args::curve, "Points at positions in the song"),
        arg ("bars",  &Args::bars,  "Replace only the points in these bars: 3..5 for bars 3 and 4. Otherwise the whole curve")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct AutomationClear
{
    static constexpr std::string_view id = "automation.clear";
    static constexpr std::string_view doc = "Remove a value's automation, or just the points in some bars.";
    static constexpr std::string_view example = "k = track.add('Kick'); automation.set(k.vol, '1=-60dB 5=-6dB'); automation.clear(k.vol)";

    struct Args { PropertyRef value; std::optional<BarRange> bars; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("value", &Args::value, "What to leave alone again: d2.cutoff, t1.vol"),
        arg ("bars",  &Args::bars,  "Only in these bars: 3..5 for bars 3 and 4")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct AutomationCopy
{
    static constexpr std::string_view id = "automation.copy";
    static constexpr std::string_view doc = "Copy what a value does in some bars to other bars, or to another value, where it takes the place of what was there.";
    static constexpr std::string_view example = "k = track.add('Kick'); b = track.add('Bass'); automation.set(k.vol, '1=-60dB 5=-6dB'); automation.copy(k.vol, bars=1..5, to=9, on=b.vol)";

    struct Args { PropertyRef value; BarRange bars; std::optional<notation::Position> to; std::optional<PropertyRef> on; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("value", &Args::value, "What to copy: d2.cutoff, t1.vol"),
        arg ("bars",  &Args::bars,  "From these bars: 3..5 for bars 3 and 4"),
        arg ("to",    &Args::to,    "Where it begins; otherwise at the same place"),
        arg ("on",    &Args::on,    "Another value, which goes as far up its own scale; otherwise the same")
    };

    static Result<Out> run (Transaction&, const Args&);
};

/** The same for any stretch of time. */
Status copyAutomation (Transaction&, const PropertyRef& from, notation::Ticks start, notation::Ticks end, const PropertyRef& on, notation::Ticks to);

/** A point as the engine has it. Text rounds a value, so an editor that moves one point of many
    uses these. */
struct AutomationPoint
{
    notation::Ticks at = 0;
    float level = 0;            // from 0 to 1 on the value's own scale, along which curves run
    float bend = 0;             // as in notation::CurvePoint

    bool operator== (const AutomationPoint&) const = default;
};

/** Replaces a whole curve, for drags in the interface. It isn't in the registry, because
    automation.set does the same with values that can be read. */
struct AutomationDraw
{
    static constexpr std::string_view id = "automation.set";
    struct Args { PropertyRef value; std::vector<AutomationPoint> points; };      // by time
    using Out = Ok;
    static Result<Out> run (Transaction&, const Args&);
};

std::vector<AutomationPoint> automationPoints (const Project&, te::AutomatableParameter&);

/** Whether there is nothing between two values, so that a curve can only jump. */
bool isStepped (const PropertyInfo&, const te::AutomatableParameter&);

/** What a change of a property's curve is called in Change::property. */
inline constexpr std::string_view automationSuffix = " automation";

/** The curve of one property. Empty when it isn't automated. */
std::vector<notation::CurvePoint> curveOf (const Project&, Ref, const PropertyInfo&);

/** The properties of an object that have a curve. */
std::vector<PropertyInfo> automatedProperties (const Project&, Ref);

/** Every curve on an object, and for a track those of its devices: "d2.cutoff 1=200Hz 5=8kHz". */
std::string describeAutomation (const Project&, Ref);

void addAutomationCommands (Registry&);
}
