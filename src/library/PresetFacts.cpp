#include "PresetFacts.h"
#include "devices/Catalog.h"
#include "sampled/Packs.h"
#include <map>

namespace daw::presets
{
namespace
{
struct TypeFacts
{
    bool isInstrument = false, changesNotes = false, playsFile = false;
    std::string soundSetting;                           // which names a recorded sound that has to be installed
};

/** Lists ask this of every preset, and making a device isn't cheap. */
const TypeFacts& factsOf (std::string_view type)
{
    static const auto known = []
    {
        std::map<std::string, TypeFacts, std::less<>> all;
        for (auto& t : devices::catalog())
        {
            const auto device = t.create();
            auto& facts = all[std::string (t.id)];
            facts.isInstrument = device->isInstrument();
            facts.changesNotes = device->changesNotes();
            facts.playsFile = t.prepareSample != nullptr;
            for (auto& info : device->data()) if (info.kind == dsp::DataInfo::Kind::installed) facts.soundSetting = info.id;
        }
        return all;
    }();

    static const TypeFacts none;
    const auto found = known.find (type);
    return found != known.end() ? found->second : none;
}
}

bool playsNotes (const Preset& p)
{
    return factsOf (p.device).isInstrument || std::ranges::any_of (p.following, [] (auto& d) { return factsOf (d.type).isInstrument; });
}

bool isForNotes (const Preset& p)
{
    return factsOf (p.device).changesNotes && std::ranges::all_of (p.following, [] (auto& d) { return factsOf (d.type).changesNotes; });
}

std::vector<std::string> recordingsOf (const Preset& p)
{
    std::vector<std::string> found;
    const auto add = [&] (const std::string& type, const Settings& settings)
    {
        const auto& soundSetting = factsOf (type).soundSetting;
        if (soundSetting.empty()) return;
        for (auto& [setting, value] : settings) if (setting == soundSetting) found.push_back (value);
    };

    add (p.device, p.settings);
    for (auto& d : p.following) add (d.type, d.settings);
    return found;
}

std::string missingSound (const Preset& p)
{
    for (auto& id : recordingsOf (p))
        if (const auto sound = sampled::findSound (id); ! sound) return sound.error().message;
    return {};
}

bool needsSound (std::string_view device)
{
    const auto& facts = factsOf (device);
    return facts.isInstrument && (facts.playsFile || ! facts.soundSetting.empty());
}
}
