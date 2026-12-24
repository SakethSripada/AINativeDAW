#include "dsp/devices/fm/FmDevice.h"
#include "dsp/devices/fm/FmSound.h"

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
