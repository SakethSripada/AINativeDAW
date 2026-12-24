#pragma once

#include "dsp/control/Envelope.h"
#include "dsp/control/Lfo.h"
#include "dsp/synth/Connections.h"
#include <span>

namespace daw::dsp::polysynth
{
/** Values for every modulation destination, in real units. */
using Destinations = std::array<float, (std::size_t) destination::limit>;

/** Turns a level parameter into a gain. */
float levelToGain (float db);

/** Bends a modulation source without changing its ends or its sign. A curve of 1 is straight, below 1
    reacts early, above 1 late. */
float shaped (float x, float curve);

/** What shaped() takes for the curve of a connection, which is in percent. */
float curveOf (float percent);

/** What the voices share: the parameters, smoothed, and the parts of the modulation matrix
    that are in use. Advances once per control tick. */
class Patch
{
public:
    struct ActiveSlot
    {
        int source, destination, via;
        float amount;
        float curve;                    // 1 is straight, below 1 reacts early, above 1 late
    };

    explicit Patch (const ParameterTable&);

    void prepare (double sampleRate, int samplesPerTick);

    void set (std::size_t index, float value);
    void setConnections (const ConnectionList& list)            { wanted = list.slots; }

    /** Finishes every movement now. For when nothing is sounding. */
    void settle();
    void tick();

    /** Where a value is heading, as it was set. */
    float goal (int parameterIndex) const                       { return targets[(std::size_t) parameterIndex]; }
    float value (int parameterIndex) const                      { return values[(std::size_t) parameterIndex]; }
    template <typename Choice> Choice choice (int index) const  { return (Choice) whole (index); }

    /** For lists and whole numbers. */
    int whole (int parameterIndex) const                        { return (int) value (parameterIndex); }

    const Destinations& destinations() const                    { return destinationValues; }

    /** The highest value of a parameter that connections can reach at the present settings, by the
        destination that moves it. For how long notes can take to fade. */
    float highest (int parameter, int destination) const;

    /** Moves a destination by a share of its range. */
    float modulated (int destinationIndex, float share) const;

    std::span<const ActiveSlot> slots() const                   { return { active.data(), numActive }; }
    bool isSourceUsed (int source) const                        { return usedSources[(std::size_t) source]; }

    /** Those that a connection reaches, each once. */
    std::span<const int> movedDestinations() const              { return { moved.data(), numMoved }; }
    bool isEnvelopeMoved (int index) const                      { return movedEnvelopes[(std::size_t) index]; }

    EnvelopeSettings envelope (int index) const                 { return envelope (index, destinationValues); }
    EnvelopeSettings envelope (int index, const Destinations&) const;

    /** The LFO as set, with the rate from the tempo when synced. */
    LfoSettings lfo (int index, double beatsPerMinute) const;

private:
    struct Slot
    {
        Connection now;                 // its amount and curve follow those that are wanted
        float fade = 0;                 // rises to 1 while the ends of the connection stay the same
    };

    int optionalSamples (int parameterIndex) const;
    void refresh (std::size_t index);
    void updateSlots (float fadeStep, float follow);

    const ParameterTable& table;
    std::vector<float> targets, values, normalTargets, followers, normals;     // one for each parameter
    std::vector<char> isMoving;
    std::vector<int> moving;
    std::size_t numMoving = 0;

    std::vector<int> destinationOf;             // for each parameter, or -1
    Destinations destinationValues {}, destinationNormals {};

    std::array<Connection, numModSlots> wanted {};
    std::array<Slot, numModSlots> modSlots {};
    std::array<ActiveSlot, numModSlots> active {};
    std::size_t numActive = 0;
    std::array<bool, (std::size_t) source::count> usedSources {};

    std::array<int, (std::size_t) destination::limit> moved {};
    std::size_t numMoved = 0;
    std::array<bool, (std::size_t) destination::limit> isMoved {};
    std::array<bool, (std::size_t) numEnvelopes> movedEnvelopes {};

    double rate = 48000;
    float smoothing = 1, slotFadeStep = 1;
};
}
