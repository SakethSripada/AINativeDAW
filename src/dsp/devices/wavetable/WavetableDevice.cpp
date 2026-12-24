#include "dsp/devices/wavetable/WavetableDevice.h"
#include "dsp/devices/wavetable/WavetableSound.h"
#include "dsp/synth/FactoryTables.h"

namespace daw::dsp
{
using namespace wavetable;
namespace p = wavetable::parameter;

namespace
{
struct TableData final : PreparedData { std::shared_ptr<const Wavetable> table; };
}

WavetableDevice::WavetableDevice (TableAudio::Reader r) : SynthEngine (parameterTable()), readFile (r), shared (std::make_shared<SharedSources>()) {}


std::unique_ptr<Processor> WavetableDevice::create()        { return std::make_unique<WavetableDevice>(); }
std::unique_ptr<VoiceSound> WavetableDevice::createSound()  { return std::make_unique<WavetableSound> (shared); }

void WavetableDevice::prepare (const Setup& setup)
{
    const auto& tables = FactoryTables::shared();
    shared->kernel = fastestOscillatorKernel();
    shared->sources[subOscillator].oscillator.table = &tables.table (0);
    shared->sources[noise].oscillator = { &tables.noise (patch.whole (p::noiseType)), Warp::off, 2 };
    for (std::size_t i = 0; i < (std::size_t) numOscillators; ++i)
        builtIn[i] = &tables.table (patch.whole (p::of ((int) i, p::table)));
    isOffline = setup.isOffline;
    SynthEngine::prepare (setup);
}

DataResult WavetableDevice::prepareOwnData (int index, std::string_view text) const
{
    auto result = std::make_shared<TableData>();
    if (text.empty()) return { result };

    TableResult made;
    if (index % tableText::numPerOscillator == tableText::formula)
        made = tableFromFormula (text);
    else if (readFile == nullptr)
        made.error = "files can't be read here";
    else if (const auto audio = readFile (std::string (text), made.error); made.error.empty())
        made = tableFromAudio (audio);

    if (made.table == nullptr) return { nullptr, std::move (made.error) };
    result->table = std::move (made.table);
    return { result };
}

void WavetableDevice::setOwnData (int index, std::shared_ptr<const PreparedData> data)
{
    const auto& table = static_cast<const TableData&> (*data).table;
    {
        const std::scoped_lock hold (shownMutex);
        shown.at ((std::size_t) index) = table;
    }
    shared->incoming.at ((std::size_t) index).publish (table);
}

std::shared_ptr<const Wavetable> WavetableDevice::userTable (int oscillator) const
{
    const std::scoped_lock hold (shownMutex);
    const auto first = (std::size_t) (oscillator * tableText::numPerOscillator);
    return shown[first + tableText::file] != nullptr ? shown[first + tableText::file] : shown[first + tableText::formula];
}

void WavetableDevice::refreshSound()
{
    for (std::size_t i = 0; i < shared->userTables.size(); ++i)
    {
        auto& file = shared->incoming[i * tableText::numPerOscillator + tableText::file];
        auto& formula = shared->incoming[i * tableText::numPerOscillator + tableText::formula];
        const bool hasNewFile = file.update(), hasNewFormula = formula.update();
        if (hasNewFile || hasNewFormula)
            shared->userTables[i] = file.latest() ? file.latest() : formula.latest();
    }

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
    const int wantedNoise = patch.whole (p::noiseType);
    if (const auto* found = isOffline ? &tables.noise (wantedNoise) : tables.noiseIfReady (wantedNoise)) hiss.oscillator = { found, Warp::off, 2 };
    hiss.isOn = isHeard (p::noiseLevel, wavetable::destination::noiseLevel);
    hiss.toBus = busesFor (patch.choice<Route> (p::noiseRoute));
}

SourceConfig WavetableDevice::oscillatorConfig (int i)
{
    const auto* table = shared->userTables[(std::size_t) i].get();

    // While a built-in table is still being made, the one before plays on.
    if (table == nullptr)
    {
        const auto& tables = FactoryTables::shared();
        const int wanted = patch.whole (p::of (i, p::table));
        if (const auto* found = isOffline ? &tables.table (wanted) : tables.tableIfReady (wanted)) builtIn[(std::size_t) i] = found;
        table = builtIn[(std::size_t) i];
    }

    SourceConfig config;
    config.oscillator = { table,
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
