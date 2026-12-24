#pragma once

#include "base/Result.h"
#include <juce_core/juce_core.h>
#include <string>
#include <utility>
#include <vector>

/** Presets as text. One for a single device is a list of settings:

        device = drum
        category = drum snare
        genres = trap

        model = Snare
        length = 60%

    One for a chain has a part for each device, in the order that the sound goes through them:

        chain
        category = bell fm
        character = dark digital
        genres = plugg trap
        note = C5
        macro1 = Tone: wavetable.osc1.modAmount 8%..35%, reverb.highCut 4kHz..14kHz

        [wavetable]
        osc1.modMode = Phase

        [reverb]
        decay = 3s

        [m1 lfo]
        length = 1/8D
        route = wavetable.filter1.cutoff 40%

    A second device of one kind is [eq2]. Macros and routes can also move the settings of a
    modulator, m1.phase, and a route the macro1.value. Both can end in curve=0.5, which bends the
    way there. Lines that start with # are comments. It isn't a
    script, so a preset from a stranger can't do anything but set up devices. */
namespace daw::presets
{
using Settings = std::vector<std::pair<std::string, std::string>>;

struct Preset
{
    struct Device
    {
        std::string type;                               // the device's type id
        Settings settings;                              // what differs from its defaults
        bool operator== (const Device&) const = default;
    };

    /** A setting that a macro moves. The device is one of deviceNames(), or a modulator. */
    struct Target
    {
        std::string device, setting, from, to;
        std::string curve {};                           // how the way bends, from -1 to 1; empty leaves it to the macro
        bool operator== (const Target&) const = default;
    };

    /** The first four mean the same in every preset: tone, movement, shape and space. */
    struct Macro
    {
        int number = 1;                                 // 1 to 8
        std::string name;
        std::vector<Target> targets;
        bool operator== (const Macro&) const = default;
    };

    /** A setting called "route" names what it moves and how far; there can be several. */
    struct Modulator
    {
        std::string name, type;                         // "m1", "lfo"
        Settings settings;
        bool operator== (const Modulator&) const = default;
    };

    std::string name, device;                           // of a chain, its first device
    std::string category;                               // "bell fm". See PresetWords.h for this and the next two
    std::vector<std::string> characters, genres;
    std::string note;                                   // what to play to hear it, if not the usual
    std::string tags;                                   // other words to search by, separated by spaces
    Settings settings;                                  // of the first device
    std::vector<Device> following;                      // the rest of a chain
    std::vector<Macro> macros;
    std::vector<Modulator> modulators;
    bool isFactory = false;

    bool isChain() const                                { return ! following.empty() || ! modulators.empty(); }

    /** What the devices are called in the text, in their order: "wavetable", "eq", "eq2". */
    std::vector<std::string> deviceNames() const;

    std::string toString() const;
};

/** Reads the text form. The name comes from the file. */
Result<Preset> parse (std::string name, const juce::String& text);
}
