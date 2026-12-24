#include "dsp/devices/wavetable/WavetableDevice.h"
#include "dsp/devices/wavetable/WavetableSound.h"
#include "dsp/synth/FactoryTables.h"

namespace daw::dsp
{
using namespace wavetable;
namespace p = wavetable::parameter;

WavetableDevice::WavetableDevice() : SynthEngine (parameterTable()), shared (std::make_shared<SharedSources>()) {}

std::unique_ptr<Processor> WavetableDevice::create()        { return std::make_unique<WavetableDevice>(); }
std::unique_ptr<VoiceSound> WavetableDevice::createSound()  { return std::make_unique<WavetableSound> (shared); }

void WavetableDevice::prepare (const Setup& setup)
{
    const auto& tables = FactoryTables::shared();
    shared->kernel = fastestOscillatorKernel();
    shared->sources[subOscillator].oscillator.table = &tables.table (0);
    shared->sources[noise].oscillator = { &tables.noise (0), Warp::off, 2 };
    SynthEngine::prepare (setup);
}

void WavetableDevice::setUserTable (int oscillator, std::shared_ptr<const Wavetable> table)
{
    shared->incoming.at ((std::size_t) oscillator).publish (std::move (table));
}

void WavetableDevice::refreshSound()
{
    for (std::size_t i = 0; i < shared->incoming.size(); ++i)
        if (shared->incoming[i].update())
            shared->userTables[i] = shared->incoming[i].latest();

    for (int i = 0; i < numOscillators; ++i)
        shared->sources[(std::size_t) i] = oscillatorConfig (i);

    const auto& tables = FactoryTables::shared();
    const auto slots = patch.slots();

    const auto isHeard = [&] (int level, int levelDestination)
    {
        return patch.value (level) > silentDb
                || std::any_of (slots.begin(), slots.end(), [=] (const auto& slot) { return slot.destination == levelDestination; });
    };

    auto& sub = shared->sources[subOscillator];
    sub.oscillator = { &tables.table (0), Warp::off, 1 };
    sub.isOn = isHeard (p::subLevel, wavetable::destination::subLevel);
    sub.toBus = busesFor (patch.choice<Route> (p::subRoute));

    auto& hiss = shared->sources[noise];
    hiss.oscillator = { &tables.noise (patch.whole (p::noiseType)), Warp::off, 2 };
    hiss.isOn = isHeard (p::noiseLevel, wavetable::destination::noiseLevel);
    hiss.toBus = busesFor (patch.choice<Route> (p::noiseRoute));
}

SourceConfig WavetableDevice::oscillatorConfig (int i) const
{
    const auto* user = shared->userTables[(std::size_t) i].get();
    SourceConfig config;
    config.oscillator = { user != nullptr ? user : &FactoryTables::shared().table (patch.whole (p::of (i, p::table))),
                          patch.choice<Warp> (p::of (i, p::warpMode)), patch.whole (p::of (i, p::unison)) };
    config.isOn = patch.whole (p::of (i, p::isOn)) == 1;
    config.toBus = busesFor (patch.choice<Route> (p::of (i, p::route)));
    config.modMode = patch.choice<ModMode> (p::of (i, p::modMode));

    switch (patch.choice<ModInput> (p::of (i, p::modSource)))
    {
        case ModInput::otherOscillator:     config.modulator = i == 0 ? oscillator2 : oscillator1; break;
        case ModInput::sub:                 config.modulator = subOscillator; break;
        case ModInput::noise:               config.modulator = noise; break;
    }

    return config;
}
}
