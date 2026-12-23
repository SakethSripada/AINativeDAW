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

/** The curve of one property. Empty when it isn't automated. */
std::vector<notation::CurvePoint> curveOf (const Project&, Ref, const PropertyInfo&);

/** The properties of an object that have a curve. */
std::vector<PropertyInfo> automatedProperties (const Project&, Ref);

/** Every curve on an object, and for a track those of its devices: "d2.cutoff 1=200Hz 5=8kHz". */
std::string describeAutomation (const Project&, Ref);

void addAutomationCommands (Registry&);
}
