#include "dsp/devices/fm/FmDevice.h"
#include "dsp/devices/fm/FmSound.h"
#include <bit>

namespace daw::dsp
{
using namespace fm;
namespace p = fm::parameter;
namespace d = fm::destination;

FmDevice::FmDevice() : SynthEngine (parameterTable()), shared (std::make_shared<SharedState>())
{
    updateTail();
}

std::unique_ptr<VoiceSound> FmDevice::createSound()     { return std::make_unique<FmSound> (shared); }

void FmDevice::prepare (const Setup& setup)
{
    (void) waves();
    shared->kernels = fastestKernels();
    SynthEngine::prepare (setup);
    updateVoiceLimit();
}

void FmDevice::setParameter (std::size_t index, float value)
{
    SynthEngine::setParameter (index, value);
    const auto isIn = [=] (int first, int count) { return index >= (std::size_t) first && index < (std::size_t) (first + count); };
    if (index >= (std::size_t) p::operatorBase || isIn (p::of (0, p::filterOn), numFilters * p::numPerFilter)) updateTail();
}

/** The slowest that anything heard can fade, on the lowest keys and with whatever scales the times. */
void FmDevice::updateTail()
{
    SynthEngine::updateTail();
    updateVoiceLimit();

    float longest = 0;
    for (int i = 0; i < numOperators; ++i)
        if (patch.goal (p::of (i, p::isOn)) == 1.0f)
            longest = std::max (longest, patch.highest (p::of (i, p::release), d::of (i, d::release)) * std::exp2 (patch.goal (p::of (i, p::keyTimes)) * 0.05f));

    // Filters ring on, the longer the more they resonate.
    float resonance = 0;
    for (int i = 0; i < numFilters; ++i)
        if (patch.goal (p::of (i, p::filterOn)) == 1.0f) resonance = std::max (resonance, patch.highest (p::of (i, p::resonance), d::of (i, d::resonance)) * 0.01f);

    constexpr float settling = 0.45f;
    operatorRelease.store (longest * patch.highest (p::times, d::times) * 0.01f + settling + (float) Voice::longestRing * resonance * resonance, std::memory_order_relaxed);
}

/** What a voice costs grows with its operators and connections, and most of all with those in a circle, which go
    sample by sample. The shares of a core were measured on a server with 2.1 GHz, for 48 kHz. */
void FmDevice::updateVoiceLimit()
{
    constexpr double budget = 0.55, voice = 0.003, circlingSine = 0.0045, circlingTable = 0.0075,
                     operatorOnce = 0.0006, operatorCopy = 0.0003, linkOnce = 0.00005, linkCopy = 0.000045;

    Graph::Inputs inputs {};
    std::uint8_t heard = 0;
    const auto isOn = [&] (int i) { return patch.goal (p::of (i, p::isOn)) == 1.0f; };

    for (int i = 0; i < numOperators; ++i)
    {
        if (! isOn (i)) continue;
        if (patch.highest (p::of (i, p::output), d::of (i, d::output)) > 0.0f) heard = (std::uint8_t) (heard | (1u << i));
        for (int by = 0; by < numOperators; ++by)
            if (isOn (by) && patch.highest (p::modulation (i, by), d::modulation (i, by)) > 0.0f)
                inputs[(std::size_t) i] = (std::uint8_t) (inputs[(std::size_t) i] | (1u << by));
    }

    const auto graph = Graph::of (inputs, heard);
    const double copies = patch.goal (p::unison);
    double cost = voice;

    for (const auto& step : std::span (graph.steps).first ((std::size_t) graph.numSteps))
        for (const int i : std::span (step.members).first ((std::size_t) step.numMembers))
        {
            if (step.isLoop) cost += (int) patch.goal (p::of (i, p::wave)) == wave::sine ? circlingSine : circlingTable;
            else             cost += operatorOnce + operatorCopy * copies + std::popcount (inputs[(std::size_t) i]) * (linkOnce + linkCopy * copies);
        }

    // Part of it goes with the voices' own rate, and what is worked out at every control tick with the device's.
    const double rate = 0.6 * context.sampleRate * context.oversampling / 96000 + 0.4 * context.sampleRate / 48000;
    affordable.store (std::clamp ((int) (budget / (cost * rate)), 1, maxVoices), std::memory_order_relaxed);
}

std::span<const MeterInfo> FmDevice::meters() const
{
    static constexpr MeterInfo info[] { { "voices", "Playing voices", Unit::none }, { "voiceLimit", "Most voices with these settings", Unit::none } };
    return info;
}

float FmDevice::meterValue (std::size_t index) const
{
    return index == 1 ? (float) voiceLimit() : SynthEngine::meterValue (index);
}

double FmDevice::tailSeconds() const
{
    return std::min (SynthEngine::tailSeconds(), (double) operatorRelease.load (std::memory_order_relaxed));
}

void FmDevice::refreshSound()
{
    for (int i = 0; i < numOperators; ++i)
    {
        auto& o = shared->operators[(std::size_t) i];
        o.isOn = patch.whole (p::of (i, p::isOn)) == 1;
        o.wave = patch.whole (p::of (i, p::wave));
        o.tuning = patch.choice<Tuning> (p::of (i, p::tuning));
        o.toBus = busesFor (patch.choice<Route> (p::of (i, p::route)));
    }
}
}
