#include "dsp/devices/kit/KitParameters.h"
#include <deque>
#include <string>

namespace daw::dsp::kit
{
namespace
{
constexpr std::string_view chokes[] { "Off", "1", "2" };

struct Table
{
    std::deque<std::string> strings;            // that the infos point to
    std::vector<ParameterInfo> infos;

    std::string_view keep (std::string text)    { return strings.emplace_back (std::move (text)); }

    void add (const Pad& pad, ParameterInfo info, float value)
    {
        info.id = keep (std::string (pad.id) + "." + std::string (info.id));
        std::string name (info.name);
        name[0] = (char) (name[0] | 0x20);
        info.name = keep (std::string (pad.name) + " " + name);
        info.defaultValue = value;
        infos.push_back (info);
    }

    Table()
    {
        using P = drum::Parameter;

        for (auto& pad : pads)
        {
            const auto take = [&] (P p, float value) { add (pad, drum::parameterTable[p], value); };
            take (P::model, (float) pad.model);
            take (P::transpose, pad.transpose);
            take (P::length, pad.length);
            take (P::snap, 50);
            take (P::body, pad.body);
            take (P::noise, pad.noise);
            take (P::brightness, pad.brightness);
            take (P::drive, 0);
            take (P::pan, pad.pan);
            take (P::level, pad.level);
            add (pad, { "choke", "Choke", 0, 2, 0, Unit::none, Scale::linear, chokes, "Drums with the same number cut each other off, as open and closed hats do." }, (float) pad.choke);
        }

        for (auto p : { P::velocity, P::variation, P::width, P::tune }) infos.push_back (drum::parameterTable[p]);
        auto& tuning = infos.back();
        tuning.min = -1200;
        tuning.max = 1200;
        tuning.description = "Shifts the pitch of the whole kit.";
        infos.push_back (drum::parameterTable[P::level]);
    }
};
}

const std::vector<ParameterInfo>& parameterTable()
{
    static const Table table;
    return table.infos;
}

int padForKey (int key)
{
    constexpr std::pair<int, int> others[] { { 43, 41 }, { 47, 45 }, { 50, 48 }, { 52, 49 }, { 55, 49 }, { 57, 49 }, { 53, 51 }, { 59, 51 }, { 69, 54 }, { 70, 54 }, { 61, 60 }, { 62, 63 }, { 76, 75 }, { 77, 75 } };
    for (auto [from, to] : others) if (key == from) key = to;
    for (std::size_t i = 0; i < numPads; ++i) if (pads[i].key == key) return (int) i;
    return -1;
}
}
