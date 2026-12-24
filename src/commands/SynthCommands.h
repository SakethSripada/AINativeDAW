#pragma once

#include "commands/Registry.h"

/** What is done inside a synth. */
namespace daw::commands
{
/** Connections are kept as one text, the property "connections", so they can also be written there. */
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

struct DeviceAlgorithm
{
    static constexpr std::string_view id = "device.algorithm";
    static constexpr std::string_view doc = "Connect the operators of an FM synth in one of the usual ways. Switches those on that it needs, and keeps amounts that are set already.";
    static constexpr std::string_view example = "p = track.add('Bell'); d = device.add(p, 'fm'); device.algorithm(d, 'Two pairs')";

    struct Args { DeviceRef device; std::string name; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device", &Args::device, "The FM synth"),
        arg ("name",   &Args::name,   "Such as 'One pair', 'Stack of four', 'Diamond' or 'All alone'; a wrong one lists all")
    };

    static Result<Out> run (Transaction&, const Args&);
};

struct DeviceSaveTable
{
    static constexpr std::string_view id = "device.saveTable";
    static constexpr std::string_view doc = "Write the wavetable that a synth's oscillator plays to a WAV file of 2048-sample cycles, for osc1.file or for other synths. Undo doesn't delete it.";
    static constexpr std::string_view example = "p = track.add('Pad'); d = device.add(p, 'wavetable'); d.osc1.formula = 'partials: 1/h^(2-x)'; device.saveTable(d, '/samples/My table.wav')";

    struct Args { DeviceRef device; std::string file; std::optional<int> oscillator; };
    using Out = Ok;

    static constexpr auto args = std::tuple {
        arg ("device",     &Args::device,     "The synth"),
        arg ("file",       &Args::file,       "Whole path of the new file"),
        arg ("oscillator", &Args::oscillator, "1 or 2; otherwise the first").range (1, 2)
    };

    static Result<Out> run (Transaction&, const Args&);
};
}
