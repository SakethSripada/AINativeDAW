#include "DeviceText.h"
#include "base/Text.h"
#include "dsp/devices/multiband/MultibandDevice.h"
#include "notation/Pitch.h"
#include "sampled/InstrumentDevice.h"

namespace daw::commands
{
namespace
{
using sampled::InstrumentDevice;

const InstrumentDevice* instrumentOf (const devices::DevicePlugin& device)      { return dynamic_cast<const InstrumentDevice*> (device.processor()); }

/** Where kits have what people ask for most, by the General MIDI drum map. */
constexpr std::pair<int, const char*> drums[] { { 36, "kick" }, { 38, "snare" }, { 40, "snare 2" }, { 37, "rim" }, { 39, "clap" }, { 42, "closed hat" }, { 44, "pedal hat" }, { 46, "open hat" },
                                                { 41, "low tom" }, { 45, "mid tom" }, { 48, "high tom" }, { 49, "crash" }, { 51, "ride" }, { 54, "tambourine" }, { 56, "cowbell" }, { 70, "maracas" } };

bool isDrumSound (const std::string& text)
{
    const auto sound = sampled::findSound (text);
    return sound && sound->category == "drums";
}

/** 1 to 8 for c1 to c8, or else 0. */
std::size_t controlNumber (const std::string& name)
{
    return name.size() == 2 && name[0] == 'c' && name[1] >= '1' && name[1] <= '8' ? (std::size_t) (name[1] - '0') : 0;
}
}

std::string rangeOf (const sampled::SfzSound& sound, bool isKit)
{
    auto text = " plays " + notation::printPitch (sound.lowestKey) + " to " + notation::printPitch (sound.highestKey);

    // Marching drums and orchestral ones have other maps, and lack some of these.
    const auto has = [&] (int key) { return sound.ownKeys[(std::size_t) key]; };
    if (! isKit || ! has (36) || ! has (38) || ! has (42) || ! has (46)) return text;

    std::string names;
    for (auto [key, name] : drums) if (has (key)) names += (names.empty() ? ": " : ", ") + std::string (name) + " " + notation::printPitch (key);
    return text + names;
}

std::string rangeOf (const sampled::Sound& sound)
{
    const auto read = sampled::readSfz (sound.file, sound.folder);
    return read ? rangeOf (*read, sound.category == "drums") : " can't be used: " + read.error().message;
}

namespace
{
std::string describeSound (const devices::DevicePlugin& device, const InstrumentDevice& instrument)
{
    const auto name = device.dataText (InstrumentDevice::soundName), file = device.dataText (InstrumentDevice::soundFile);
    if (name.empty() && file.empty()) return " no sound, so it is silent; sound.list('piano') tells what its sound can be";

    const auto sound = instrument.sound();
    if (sound == nullptr) return {};
    auto text = rangeOf (*sound, file.empty() && isDrumSound (name));

    const auto count = std::min (sound->controls.size(), sampled::instrument::numControls);
    for (std::size_t i = 0; i < count; ++i) text += (i == 0 ? "; controls c" : ", c") + std::to_string (i + 1) + " " + quoteText (sound->controls[i].name);
    return text;
}

std::string describeSplits (const devices::DevicePlugin& device)
{
    using namespace dsp::multiband;
    std::vector<float> values;
    for (auto* p : device.parameters()) values.push_back (p->getCurrentExplicitValue());

    const int numBands = juce::jlimit (1, maxBands, 1 + juce::roundToInt (values[indexOf (Global::bands)]));
    const auto splits = splitsFrom (values, numBands);
    std::string text;
    bool isMoved = false;

    for (std::size_t i = 0; i + 1 < (std::size_t) numBands; ++i)
    {
        isMoved = isMoved || std::abs (splits[i] - values[indexOf (Global::split1) + i]) > 0.01f * splits[i];
        text += (i == 0 ? " " : ", ") + printNumber (std::round (splits[i]), Unit::hertz);
    }

    return isMoved ? " splits in use, kept in order:" + text : "";
}
}

std::string describeUse (const devices::DevicePlugin& device)
{
    if (const auto* instrument = instrumentOf (device))                                         return describeSound (device, *instrument);
    if (dynamic_cast<const dsp::MultibandDevice*> (device.processor()) != nullptr)               return describeSplits (device);
    return {};
}

PropertyInfo withNotice (PropertyInfo p)
{
    const auto number = controlNumber (p.name);
    if (number == 0) return p;

    p.set = [number, name = p.name, set = std::move (p.set)] (Transaction& t, Ref ref, const std::string& text) -> Status
    {
        if (auto status = set (t, ref, text); ! status) return status;
        const auto* device = dynamic_cast<const devices::DevicePlugin*> (t.project.device (ref.number));
        const auto* parameter = device != nullptr ? device->getAutomatableParameterByID (name).get() : nullptr;
        const auto sound = parameter != nullptr && parameter->getCurrentExplicitValue() != 0.0f ? instrumentOf (*device)->sound() : nullptr;

        if (sound != nullptr && number > sound->controls.size())
            t.notice (ref.toString() + "." + name + " does nothing, because this sound has " + (sound->controls.empty() ? "no controls" : "only " + std::to_string (sound->controls.size())) + " of its own");
        return Ok {};
    };

    return p;
}
}
