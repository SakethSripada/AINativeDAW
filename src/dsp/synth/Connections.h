#pragma once

#include "dsp/synth/SynthParameters.h"
#include <array>
#include <optional>

namespace daw::dsp::polysynth
{
/** One line of the modulation matrix. */
struct Connection
{
    int source = source::none, destination = destination::none, via = source::none;
    float amount = 0;                   // as a share of the destination's range, -1 to 1
    float curve = 0;                    // -100 to 100: positive reacts early, negative late

    bool isUsed() const                 { return source != source::none && destination != destination::none; }
    bool operator== (const Connection&) const = default;
};

/** All the connections of a synth. As text: "LFO 1 > filter1.cutoff 2oct, Envelope 2 > pitch 12st via Velocity".
    Amounts are in the target's own unit. Connection n is scaled by the parameter "modn.amount", so its
    number has to last: an empty place between two commas keeps the later ones where they are. */
struct ConnectionList final : PreparedData
{
    std::array<Connection, numModSlots> slots;

    /** The first one that is free, or none. */
    std::optional<int> freeSlot() const;

    bool operator== (const ConnectionList& other) const     { return slots == other.slots; }
};

struct ParsedConnections
{
    std::shared_ptr<ConnectionList> list;       // null if the text is wrong
    std::string error {};
};

ParsedConnections parseConnections (const ParameterTable&, std::string_view text);
std::string printConnections (const ParameterTable&, const ConnectionList&);

/** By what people see or by its short form: "LFO 1", "lfo1". Nothing for an unknown one. */
std::optional<int> findSource (const ParameterTable&, std::string_view name);

/** By the id of what moves: "filter1.cutoff", "osc1.pitch". */
std::optional<int> findDestination (const ParameterTable&, std::string_view id);

/** Between a share of a destination's range and the unit that it moves in, which for frequencies is
    octaves and for times is a factor. */
struct AmountScale
{
    std::string_view unit;              // "oct", "st", "dB", "%"; "x" goes in front of a factor
    double full = 1;                    // a share of 1, in that unit

    bool isFactor() const               { return unit == "x"; }
    double shareOf (double amount) const;
    double amountOf (double share) const;
};

AmountScale amountScale (const ParameterTable&, int destination);

/** "2oct", "-6dB", "x4". */
std::string printAmount (const ParameterTable&, int destination, float share);

struct ParsedAmount { float share = 0; std::string error {}; };
ParsedAmount parseAmount (const ParameterTable&, int destination, std::string_view text);
}
