#include "ConnectionCommands.h"
#include "commands/Properties.h"
#include "devices/DevicePlugin.h"
#include "dsp/synth/Connections.h"
#include "dsp/synth/SynthEngine.h"

namespace daw::commands
{
namespace
{
namespace polysynth = dsp::polysynth;

/** A synth's connections, taken out to be changed and put back as one text. */
struct Matrix
{
    Ref ref;
    const devices::DevicePlugin* device = nullptr;
    const polysynth::ParameterTable* table = nullptr;
    polysynth::ConnectionList list;

    static Result<Matrix> of (const Project& project, DeviceRef ref)
    {
        Matrix m { ref };
        m.device = dynamic_cast<const devices::DevicePlugin*> (project.device (ref.number));
        const auto* synth = m.device != nullptr ? dynamic_cast<const polysynth::SynthEngine*> (m.device->processor()) : nullptr;
        if (synth == nullptr) return Error { Ref (ref).toString() + " is not a synth with connections" };

        m.table = &synth->table();
        const auto parsed = polysynth::parseConnections (*m.table, m.device->dataText (polysynth::text::connections));
        if (parsed.list != nullptr) m.list = *parsed.list;
        return m;
    }

    Result<int> source (const std::string& name) const
    {
        if (const auto found = polysynth::findSource (*table, name)) return *found;
        std::string all;
        for (std::size_t i = 1; i < table->sourceNames.size(); ++i) all += (i > 1 ? ", " : "") + std::string (table->sourceNames[i]);
        return Error { "there is no source '" + name + "'; there are " + all };
    }

    Result<int> target (const std::string& id) const
    {
        if (const auto found = polysynth::findDestination (*table, id)) return *found;
        return Error { "nothing can move '" + id + "'; help('" + std::string (device->type()->id) + " connections') lists what can be moved" };
    }

    Status write (Transaction& t) const
    {
        const auto property = findProperty (t.project, ref, "connections");
        if (! property) return property.error();
        return setProperty (t, ref, *property, polysynth::printConnections (*table, list));
    }

    /** Each connection has a parameter that scales it, for automation. A new one starts at all of it. */
    Status resetScale (Transaction& t, int slot) const
    {
        const auto property = findProperty (t.project, ref, "mod" + std::to_string (slot + 1) + ".amount");
        if (! property) return property.error();
        return setProperty (t, ref, *property, "100%");
    }
};
}

Result<Ok> DeviceConnect::run (Transaction& t, const Args& a)
{
    auto matrix = Matrix::of (t.project, a.device);
    if (! matrix) return matrix.error();

    const auto source = matrix->source (a.source), target = matrix->target (a.target), via = a.via ? matrix->source (*a.via) : Result<int> (polysynth::source::none);
    if (! source) return source.error();
    if (! target) return target.error();
    if (! via)    return via.error();

    const auto amount = polysynth::parseAmount (*matrix->table, *target, a.amount);
    if (! amount.error.empty()) return Error { amount.error };

    auto& slots = matrix->list.slots;
    const auto same = std::find_if (slots.begin(), slots.end(), [&] (auto& c) { return c.source == *source && c.destination == *target; });
    const auto slot = same != slots.end() ? std::optional ((int) (same - slots.begin())) : matrix->list.freeSlot();
    if (! slot) return Error { "all " + std::to_string (slots.size()) + " connections are in use" };

    slots[(std::size_t) *slot] = { *source, *target, *via, amount.share, (float) a.curve.value_or (0.0) };
    if (auto status = matrix->write (t); ! status) return status;
    return matrix->resetScale (t, *slot);
}

Result<Ok> DeviceDisconnect::run (Transaction& t, const Args& a)
{
    auto matrix = Matrix::of (t.project, a.device);
    if (! matrix) return matrix.error();

    const auto source = a.source ? matrix->source (*a.source) : Result<int> (0), target = a.target ? matrix->target (*a.target) : Result<int> (0);
    if (! source) return source.error();
    if (! target) return target.error();

    // The others keep their places, because parameters scale them by number.
    auto& slots = matrix->list.slots;
    int numRemoved = 0;
    for (std::size_t i = 0; i < slots.size(); ++i)
        if (slots[i].isUsed() && (! a.source || slots[i].source == *source) && (! a.target || slots[i].destination == *target))
        {
            slots[i] = {};
            ++numRemoved;
            if (auto status = matrix->resetScale (t, (int) i); ! status) return status;
        }

    if (numRemoved == 0) return Error { "there is no such connection" };
    return matrix->write (t);
}
}
