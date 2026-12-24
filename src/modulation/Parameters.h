#pragma once

#include "dsp/Processor.h"

/** What each kind of modulator can be set to. */
namespace daw::modulation
{
enum class Type { lfo, steps, envelope, follower, random, notes, macro };

struct TypeInfo
{
    Type type;
    std::string_view id;                // saved in projects
    std::string_view name;
    std::string_view description;
    std::span<const dsp::ParameterInfo> parameters;
};

std::span<const TypeInfo> types();
const TypeInfo& infoFor (Type);
const TypeInfo* findType (std::string_view id);

// The places of the parameters in each type's list.
struct LfoParameter      { enum { shape, sync, length, rate, phase, swing, smooth, start, delay, rise, polarity, seed }; };
struct StepsParameter    { enum { length, glide, start }; };
struct EnvelopeParameter { enum { delay, attack, hold, decay, sustain, release, retrigger }; };
struct FollowerParameter { enum { gain, attack, hold, release, lowCut, highCut, mode }; };
struct RandomParameter   { enum { sync, length, rate, smooth, chance, levels, polarity, seed }; };
struct NotesParameter    { enum { follow, low, high, count, glide }; };
struct MacroParameter    { enum { value }; };

enum class LfoShape { sine, triangle, sawUp, sawDown, square, random, smoothRandom, custom };
enum class FollowerMode { peak, rms, hits };
enum class NotesFollow { pitch, velocity, count };
}
