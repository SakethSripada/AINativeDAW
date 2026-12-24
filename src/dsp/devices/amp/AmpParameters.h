#pragma once

#include "dsp/devices/CommonParameters.h"
#include "dsp/impulse/CabinetBody.h"

namespace daw::dsp::amp
{
enum Parameter : std::size_t
{
    model, gain, bright, tight, bass, middle, treble, presence, depth, master, sag, gate,
    cabinet, position, distance, room, spread, mix, output, bypass, numParameters
};

enum class Model { clean, breakup, crunch, highGain, bass, numModels };

using Values = std::array<float, numParameters>;

inline constexpr std::string_view modelNames[] { "Clean", "Breakup", "Crunch", "High Gain", "Bass" };

constexpr ParameterInfo knob (std::string_view id, std::string_view name, float usual, std::string_view description)
{
    return { .id = id, .name = name, .max = 100, .defaultValue = usual, .unit = Unit::percent, .description = description };
}

inline constexpr std::array<ParameterInfo, numParameters> table
{{
    common::choice ("model", "Model", modelNames, 1,
                    "How many tubes the sound goes through and how hard they are driven: Clean stays open, Breakup growls when you dig in, Crunch and High Gain sustain, and Bass keeps its lows."),
    knob ("gain", "Gain", 50, "How hard the first tubes are driven. More distorts and sustains."),
    common::toggle ("bright", "Bright", false, "Lets more highs into the first tube, mostly at low gain."),
    knob ("tight", "Tight", 30, "Takes lows away before the distortion, so that low notes don't get muddy."),
    knob ("bass", "Bass", 50, "The lows of the tone controls, which act on each other as in a real amplifier."),
    knob ("middle", "Middle", 50, "The mids of the tone controls. Lower is hollow, higher cuts through."),
    knob ("treble", "Treble", 50, "The highs of the tone controls."),
    knob ("presence", "Presence", 30, "Brightness of the power stage, above the tone controls."),
    knob ("depth", "Depth", 30, "Weight of the power stage around 90 Hz."),
    knob ("master", "Master", 40, "How hard the power stage is driven. More compresses and thickens."),
    knob ("sag", "Sag", 30, "How much the supply gives way under loud notes, so that they bloom."),
    knob ("gate", "Gate", 0, "Closes when you stop playing, so that the noise of a hot amplifier stays out; off at 0."),
    common::choice ("cabinet", "Cabinet", CabinetBody::names, 3, "The speakers. A cabinet file of your own takes their place. Off gives the sound of the amplifier alone."),
    knob ("micPosition", "Mic Position", 30, "Where the microphone looks: at the middle of the cone it is bright, at the edge mellow."),
    knob ("micDistance", "Mic Distance", 10, "How far the microphone stands from the speaker."),
    knob ("room", "Room", 0, "Adds a small room around the cabinet."),
    knob ("spread", "Spread", 0, "Gives each side a microphone of its own, which makes the sound wide."),
    common::mix,
    common::output,
    common::bypass
}};
}
