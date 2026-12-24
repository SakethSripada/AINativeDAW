#pragma once

#include "dsp/devices/CommonParameters.h"
#include "dsp/sample/Slices.h"
#include <array>
#include <cmath>
#include <span>

namespace daw::dsp::slicer
{
enum Parameter : std::size_t
{
    sliceMode, sensitivity, grid, parts, minLength,
    playMode, baseNote, choke, voices, reverse,
    followTempo, pitch, tune,
    fadeIn, fadeOut, velocity,
    filterType, cutoff, resonance,
    pan, level,
    numParameters
};

enum class PlayMode { slice, gate, through };

inline constexpr std::string_view sliceModes[] { "Transients", "Grid", "Equal", "Manual" };
inline constexpr std::string_view grids[] { "1 bar", "1/2", "1/4", "1/8", "1/16", "1/32" };
inline constexpr std::string_view playModes[] { "Slice", "Gate", "Through" };
inline constexpr std::string_view tempoModes[] { "Off", "Repitch" };
inline constexpr std::string_view filterTypes[] { "Off", "Low-pass 12", "Low-pass 24", "High-pass 12", "High-pass 24", "Band-pass", "Notch" };

inline constexpr auto parameterTable = []
{
    using enum Unit;
    using enum Scale;
    std::array<ParameterInfo, numParameters> t {};

    t[sliceMode]   = { "sliceMode", "Slice by", 0, 3, 0, none, linear, sliceModes, "Cuts at hits, on the beat, into equal parts, or only at your own markers." };
    t[sensitivity] = { "sensitivity", "Sensitivity", 0, 100, 50, percent, linear, {}, "How faint a hit can be and still start a slice." };
    t[grid]        = { "grid", "Grid", 0, 5, 3, none, linear, grids, "The note length of each slice when cutting on the beat." };
    t[parts]       = { "parts", "Parts", 2, 64, 16, none, linear, {}, "How many equal parts to cut." };
    t[minLength]   = { "minLength", "Shortest slice", 10, 500, 40, milliseconds, logarithmic, {}, "Hits closer together than this share a slice." };
    t[playMode]    = { "playMode", "Mode", 0, 2, 0, none, linear, playModes, "Play the whole slice, stop with the note, or carry on through the sample." };
    t[baseNote]    = { "baseNote", "First note", 0, 115, 36, semitones, linear, {}, "The key that plays the first slice. Later slices follow upwards." };
    t[choke]       = { "choke", "Choke", 0, 1, 1, none, linear, common::offOn, "Each slice cuts off the one before." };
    t[voices]      = { "voices", "Polyphony", 1, 32, 16, none, linear, {}, "How many slices can sound at once with choke off." };
    t[reverse]     = { "reverse", "Reverse", 0, 1, 0, none, linear, common::offOn, "Plays slices backwards." };
    t[followTempo] = { "followTempo", "Follow tempo", 0, 1, 0, none, linear, tempoModes, "Repitch speeds the sample up or down to match the song." };
    t[pitch]       = { "pitch", "Pitch", -24, 24, 0, semitones, linear, {}, "Shifts all slices, changing their speed as well." };
    t[tune]        = { "tune", "Tune", -100, 100, 0, cents, linear, {}, "Fine tuning." };
    t[fadeIn]      = { "fadeIn", "Fade in", 0.01f, 10, 0.2f, milliseconds, logarithmic, {}, "Softens the start of each slice." };
    t[fadeOut]     = { "fadeOut", "Fade out", 0.1f, 200, 3, milliseconds, logarithmic, {}, "Softens the end of each slice, including one cut short." };
    t[velocity]    = { "velocity", "Velocity", 0, 100, 60, percent, linear, {}, "How much softer notes play quieter." };
    t[filterType]  = { "filterType", "Filter", 0, 6, 0, none, linear, filterTypes, "The filter each slice passes through." };
    t[cutoff]      = { "cutoff", "Cutoff", 20, 20000, 20000, hertz, logarithmic, {}, "The frequency the filter works at." };
    t[resonance]   = { "resonance", "Resonance", 0, 100, 0, percent, linear, {}, "Emphasis at the cutoff." };
    t[pan]         = { "pan", "Pan", -100, 100, 0, percent, linear, {}, "Left or right." };
    t[level]       = { "level", "Level", -60, 12, 0, decibels, linear, {}, "Output level. The lowest setting is silent." };
    return t;
}();

inline constexpr DataInfo dataTable[] { { "slices", "Slices", DataInfo::Kind::text,
    "Your own cuts, in seconds: +0.5 adds one, -0.5 takes out the one there, 0.5:pitch=2,gain=-6,pan=30,reverse changes the slice there", "+0.512 -1.25 0.7:pitch=2,reverse" } };

/** How a full set of parameter values cuts the audio, for playing it and for drawing it. */
inline SliceSettings sliceSettings (std::span<const float> values)
{
    constexpr double gridBeats[] { 4, 2, 1, 0.5, 0.25, 0.125 };
    return { (SliceMode) (int) std::lround (values[sliceMode]), values[sensitivity], gridBeats[std::lround (values[grid])],
             (int) std::lround (values[parts]), values[minLength] * 0.001 };
}
}
