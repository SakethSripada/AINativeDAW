#include "dsp/devices/fm/FmDevice.h"
#include "dsp/devices/fm/FmSound.h"

namespace daw::dsp
{
using namespace fm;
namespace p = fm::parameter;

FmDevice::FmDevice() : SynthEngine (parameterTable()), shared (std::make_shared<SharedState>())
{
    for (auto& info : parameters()) settings.push_back (info.defaultValue);
}

std::unique_ptr<VoiceSound> FmDevice::createSound()     { return std::make_unique<FmSound> (shared); }

void FmDevice::prepare (const Setup& setup)
{
    (void) waves();
    shared->kernels = fastestKernels();
    SynthEngine::prepare (setup);
}

/** The slowest that anything heard can fade, on the lowest keys and with whatever scales the times. */
void FmDevice::setParameter (std::size_t index, float value)
{
    SynthEngine::setParameter (index, value);
    settings[index] = value;
    if (index < (std::size_t) p::operatorBase) return;

    float longest = 0;
    for (int i = 0; i < numOperators; ++i)
    {
        const auto at = [&] (p::Operator which) { return settings[(std::size_t) p::of (i, which)]; };
        if (at (p::isOn) == 1.0f) longest = std::max (longest, at (p::release) * std::exp2 (at (p::keyTimes) * 0.05f));
    }

    operatorRelease.store (longest * settings[(std::size_t) p::times] * 0.01f, std::memory_order_relaxed);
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
