#pragma once

#include "dsp/synth/HeldNotes.h"
#include <deque>
#include <string>
#include <vector>

/** The controls that every synth on the shared engine has: how notes are played, two filters, four
    envelopes, six LFOs, eight macros and the connections between them. Enums give positions in the
    table; the saved names are the string ids in SynthParameters.cpp. An instrument's own controls,
    those of what makes its raw sound, follow after them. */
namespace daw::dsp::polysynth
{
constexpr int numFilters = 2, numEnvelopes = 4, numLfos = 6;
constexpr int numMacros = 8, numModSlots = 64, maxVoices = 64;

namespace parameter
{
enum Global : int
{
    voices, playMode, notePriority, velocityAmount, outputLevel,
    glideMode, glideTime, glideCurve, glideScaling,
    filterRouting,
    macros,
    numGlobals = macros + numMacros
};

enum Filter : int { filterOn, filterType, cutoff, resonance, drive, morph, keyTracking, mix, numPerFilter };
enum Envelope : int { delay, attack, hold, decay, sustain, release, attackCurve, decayCurve, numPerEnvelope };
enum Lfo : int { shape, lfoMode, sync, rate, length, startPhase, lfoDelay, rise, smoothing, numPerLfo };

constexpr int filterBase = numGlobals;
constexpr int envelopeBase = filterBase + numFilters * numPerFilter;
constexpr int lfoBase = envelopeBase + numEnvelopes * numPerEnvelope;
constexpr int amounts = lfoBase + numLfos * numPerLfo;           // one for each connection
constexpr int numShared = amounts + numModSlots;

constexpr int of (int i, Filter p)          { return filterBase + i * numPerFilter + p; }
constexpr int of (int i, Envelope p)        { return envelopeBase + i * numPerEnvelope + p; }
constexpr int of (int i, Lfo p)             { return lfoBase + i * numPerLfo + p; }
}

enum class PlayMode { poly, mono, legato };
enum class GlideMode { off, legato, always };
enum class Route { both, filter1, filter2, direct };
enum class Routing { serial, parallel };

inline constexpr std::string_view routeNames[] { "Both filters", "Filter 1", "Filter 2", "Direct" };

/** The texts that every synth has, by their place in Processor::data(). An instrument's own follow. */
namespace text
{
constexpr int connections = 0, macroNames = 1, lfoCurve = 2, numShared = lfoCurve + numLfos;
}

/** Where modulation comes from. */
namespace source
{
constexpr int none = 0, envelope = 1, lfo = envelope + numEnvelopes, macro = lfo + numLfos;
constexpr int velocity = macro + numMacros, note = velocity + 1, random = note + 1;
constexpr int pressure = random + 1, timbre = pressure + 1, wheel = timbre + 1;
constexpr int releaseVelocity = wheel + 1, secondRandom = releaseVelocity + 1, alternate = secondRandom + 1, count = alternate + 1;
}

/** What modulation can move in every synth. An instrument adds its own after these. */
namespace destination
{
enum Filter : int { cutoff, resonance, drive, morph, mix, numPerFilter };
enum Envelope : int { attack, decay, sustain, release, numPerEnvelope };

constexpr int none = 0, pitch = 1, volume = 2;
constexpr int filterBase = volume + 1;
constexpr int envelopeBase = filterBase + numFilters * numPerFilter;
constexpr int lfoRate = envelopeBase + numEnvelopes * numPerEnvelope;
constexpr int numShared = lfoRate + numLfos;

/** Room for all of an instrument's, its own included. */
constexpr int limit = 192;

constexpr int of (int i, Filter d)          { return filterBase + i * numPerFilter + d; }
constexpr int of (int i, Envelope d)        { return envelopeBase + i * numPerEnvelope + d; }

/** Full modulation of a pitch destination, in semitones either way. */
constexpr float pitchRange = 48;
}

/** What the shape Curve plays until somebody draws one: a fall that starts fast. */
inline constexpr std::string_view defaultLfoCurve = "0=1~-.4 1=-1";

/** Decibel levels at or below this are silent. */
constexpr float silentDb = -60;

/** Every control of one kind of synth, and what modulation can reach. Built once for each kind. */
struct ParameterTable
{
    struct Destination
    {
        std::string_view id, name;
        int parameter = -1;             // none for the pitches
    };

    std::vector<ParameterInfo> info;
    std::vector<char> isStepped;        // true for lists and whole numbers, which change at once instead of gliding
    std::vector<Destination> destinations;
    std::vector<std::string_view> sourceNames;
    std::vector<DataInfo> data;

    ParameterTable() = default;
    ParameterTable (ParameterTable&&) = default;
    ParameterTable (const ParameterTable&) = delete;

private:
    friend class TableBuilder;
    std::deque<std::string> strings;
};

/** Puts a table together: the shared controls first, then those that the instrument adds. */
class TableBuilder
{
public:
    TableBuilder();

    /** Goes in front of the ids and names that follow. */
    void section (const std::string& id, const std::string& name);

    void number (std::string_view id, std::string_view name, float min, float max, float value, Unit, std::string_view text);
    void logarithmic (std::string_view id, std::string_view name, float min, float max, float value, Unit, std::string_view text);
    void whole (std::string_view id, std::string_view name, float min, float max, float value, Unit, std::string_view text);
    void choice (std::string_view id, std::string_view name, std::span<const std::string_view> choices, int value, std::string_view text);

    /** For a shared control that means something else in this instrument. */
    void changeDefault (int parameterIndex, float value)    { table.info[(std::size_t) parameterIndex].defaultValue = value; }

    void destination (int parameterIndex);
    void pitchDestination (std::string_view id, std::string_view name);
    void text (DataInfo);

    ParameterTable finish();

private:
    void add (ParameterInfo, bool isStepped);
    std::string_view keep (std::string);
    void globals();
    void filter();
    void envelope (int index);
    void lfo();
    void sources();
    void texts();

    ParameterTable table;
    std::string idPrefix, namePrefix;
};

/** Between a real value and its place in the range, 0 to 1. */
float toNormal (const ParameterInfo&, float value);
float fromNormal (const ParameterInfo&, float normal);
}
