#pragma once

#include "dsp/control/TempoSync.h"
#include "dsp/devices/CommonParameters.h"
#include "dsp/impulse/SpaceLibrary.h"

namespace daw::dsp
{
struct ConvolutionParameters
{
    enum Index
    {
        space, size, decay, lowDecay, highDecay, attack, length, reverse, trueStereo,
        predelay, predelaySync, predelayNote, modulationRate, modulationDepth,
        lowCut, highCut, lowGain, highGain, width, duck, duckRelease, mix, output, bypass, count
    };

    static constexpr float lowCutOff = 20, highCutOff = 20000;

    static constexpr ParameterInfo table[]
    {
        { "space", "Space", 0, (float) SpaceLibrary::names.size() - 1, 7, Unit::none, Scale::linear, SpaceLibrary::names,
          "The room, hall, plate, spring, speaker or other thing that the sound goes through. An impulse file of your own takes its place." },
        { "size", "Size", 50, 200, 100, Unit::percent, Scale::logarithmic, {},
          "Shrinks or stretches the space. Smaller is shorter and brighter, larger is longer and darker." },
        { "decay", "Decay", 10, 200, 100, Unit::percent, Scale::logarithmic, {},
          "How long the space rings compared with how it was made. The start stays as it is." },
        { "lowDecay", "Low Decay", 0.25f, 2, 1, Unit::ratio, Scale::logarithmic, {},
          "Makes everything below 250 Hz ring longer or shorter than the rest." },
        { "highDecay", "High Decay", 0.25f, 2, 1, Unit::ratio, Scale::logarithmic, {},
          "Makes everything above 4 kHz ring longer or shorter than the rest." },
        { "attack", "Attack", 0, 1000, 0, Unit::milliseconds, Scale::linear, {},
          "Fades the start of the space in, so that it swells up behind the sound." },
        { "length", "Length", 5, 100, 100, Unit::percent, Scale::linear, {},
          "Cuts the space off early, as a gate after a reverb does." },
        common::toggle ("reverse", "Reverse", false, "Plays the space backward, so that it rises and stops."),
        common::toggle ("trueStereo", "True Stereo", true,
                        "Lets each side of the sound be heard on both sides, as in a real room. Off keeps left and right apart. Only for spaces that have both."),
        { "predelay", "Predelay", 0, 500, 0, Unit::milliseconds, Scale::linear, {},
          "Gap between the dry sound and the space when predelay sync is off." },
        common::toggle ("predelaySync", "Predelay Sync", false, "Sets the predelay as a note length instead of milliseconds."),
        { "predelayNote", "Predelay Note", 0, 11, (float) noteLengthIndex ("1/64"), Unit::none, Scale::linear, std::span (noteLengthNames).first (12),
          "Gap between the dry sound and the space when predelay sync is on." },
        { "modulationRate", "Mod Rate", 0.05f, 3, 0.4f, Unit::hertz, Scale::logarithmic, {},
          "Speed of the slow drift in the pitch of the space." },
        { "modulationDepth", "Mod Depth", 0, 100, 0, Unit::percent, Scale::linear, {},
          "Amount of drift, which makes a fixed response sound alive. It makes the space a few milliseconds late." },
        { "lowCut", "Low Cut", lowCutOff, 1000, 80, Unit::hertz, Scale::logarithmic, {}, "Keeps low end out of the space; off at 20 Hz." },
        { "highCut", "High Cut", 1000, highCutOff, highCutOff, Unit::hertz, Scale::logarithmic, {}, "Keeps high end out of the space; off at 20 kHz." },
        { "lowGain", "Low Gain", -18, 18, 0, Unit::decibels, Scale::linear, {}, "Lifts or lowers the space below about 250 Hz." },
        { "highGain", "High Gain", -18, 18, 0, Unit::decibels, Scale::linear, {}, "Lifts or lowers the space above about 4 kHz." },
        { "width", "Width", 0, 150, 100, Unit::percent, Scale::linear, {}, "Narrows the space to mono or spreads it wider." },
        { "duck", "Duck", 0, 30, 0, Unit::decibels, Scale::linear, {}, "Turns the space down while the dry sound plays." },
        { "duckRelease", "Duck Release", 20, 1000, 200, Unit::milliseconds, Scale::logarithmic, {},
          "How quickly the space comes back up after the dry sound stops." },
        { "mix", "Mix", 0, 100, 25, Unit::percent, Scale::linear, {}, "Balance between the dry sound and the space." },
        common::output,
        common::bypass
    };

    static_assert (std::size (table) == count);
};
}
