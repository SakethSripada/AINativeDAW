#pragma once

#include "commands/Registry.h"

/** The connections inside a synth: what moves what. They are kept as one text, the property
    "connections", so everything here could also be written there. */
namespace daw::commands
{
struct DeviceConnect
{
    static constexpr std::string_view id = "device.connect";
    static constexpr std::string_view doc = "Let an envelope, LFO, macro or key of a synth move one of its settings. The same source and target again changes the amount.";
    static constexpr std::string_view example = "p = track.add('Pad'); d = device.add(p, 'wavetable'); d.filter1.on = on; device.connect(d, 'LFO 1', 'filter1.cutoff', 2oct)";

    struct Args { DeviceRef device; std::string source, target, amount; std::optional<std::string> via; std::optional<double> curve; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "The synth"),
        arg ("source", &Args::source, "What moves it: Envelope 1 to 4, LFO 1 to 6, Macro 1 to 8, Velocity, Pressure, Mod wheel and others"),
        arg ("target", &Args::target, "Setting that is moved, such as filter1.cutoff, osc1.position, pitch or lfo1.rate"),
        arg ("amount", &Args::amount, "How far, in the target's unit: 2oct for frequencies, x4 for times, 12st, -6dB, 30%"),
        arg ("via",    &Args::via,    "A second source that scales the movement"),
        arg ("curve",  &Args::curve,  "Above 0 most of the movement comes early, below 0 late").range (-100, 100, Unit::percent)
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct DeviceDisconnect
{
    static constexpr std::string_view id = "device.disconnect";
    static constexpr std::string_view doc = "Remove connections of a synth: those from a source, to a target or both. With neither, all of them.";
    static constexpr std::string_view example = "p = track.add('Pad'); d = device.add(p, 'wavetable'); device.connect(d, 'LFO 1', 'pitch', .2st); device.disconnect(d, 'LFO 1')";

    struct Args { DeviceRef device; std::optional<std::string> source, target; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "The synth"),
        arg ("source", &Args::source, "Only from this source"),
        arg ("target", &Args::target, "Only to this setting")
    };

    static Result<Out> run (Transaction&, const Args&);
};
}
