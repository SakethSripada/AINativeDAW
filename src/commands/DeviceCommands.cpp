#include "DeviceCommands.h"
#include "base/Text.h"
#include "commands/AudioCommands.h"
#include "commands/SynthCommands.h"
#include "commands/Properties.h"
#include "commands/Routing.h"
#include "commands/TrackSound.h"
#include "commands/SendCommands.h"
#include "DeviceSettings.h"
#include "DeviceText.h"
#include "PluginCommands.h"
#include "PresetCommands.h"
#include "TrackSound.h"
#include "devices/DevicePlugin.h"
#include "sampled/InstrumentDevice.h"

namespace daw::commands
{
namespace
{
Error noSuch (Ref ref)      { return { "there is no " + ref.toString() }; }

/** Where a device goes if nobody says: behind the last of its sort. */
int usualPlace (const Project& project, Ref channel, te::Plugin& device)
{
    if (changesNotes (device)) return std::numeric_limits<int>::max();          // see insertDevice
    const bool instrumentsOnly = device.isSynth();
    int index = 0;
    for (auto* d : project.devicesOn (channel))
        if (! instrumentsOnly || d->isSynth()) index = project.deviceListOf (channel)->indexOf (d) + 1;
    return index;
}

/** Looks the parameter up each time, because undo can replace the device object. */
struct ParameterAccess
{
    juce::String id;

    te::AutomatableParameter* find (const Project& p, Ref ref) const
    {
        auto* owner = p.parameterOwner (ref);
        return owner != nullptr ? owner->getAutomatableParameterByID (id).get() : nullptr;
    }

    double get (const Project& p, Ref ref) const                    { auto* a = find (p, ref); return a != nullptr ? (double) a->getCurrentExplicitValue() : 0.0; }
    void set (Transaction& t, Ref ref, double value) const          { if (auto* a = find (t.project, ref)) setParameter (t, *a, (float) value); }
};

te::AutomatableParameter* bypassOf (te::Plugin& plugin)
{
    auto* device = dynamic_cast<devices::DevicePlugin*> (&plugin);
    return device != nullptr ? device->bypassParameter() : nullptr;
}

Status checkPlace (const Project& project, Ref channel, const te::Plugin& device, const te::Plugin& previous)
{
    auto& list = *project.deviceListOf (channel);
    if (list.indexOf (&device) == list.indexOf (&previous) + 1) return Ok {};
    return Error { "it can't go there: note effects come first, then the instrument, then effects" };
}

PropertyInfo onlyForInstruments (PropertyInfo p, bool canBePlugin = false)
{
    p.set = [canBePlugin, set = std::move (p.set)] (Transaction& t, Ref ref, const std::string& text) -> Status
    {
        const auto* device = dynamic_cast<devices::DevicePlugin*> (t.project.device (ref.number));
        const auto* plugin = dynamic_cast<const te::ExternalPlugin*> (t.project.device (ref.number));
        const bool isPluginWithIt = canBePlugin && plugin != nullptr && plugin->desc.isInstrument;
        if (! isPluginWithIt && (device == nullptr || ! device->takesNotes())) return Error { canBePlugin ? "only devices that play notes have it" : "only built-in devices that play notes have it" };
        return set (t, ref, text);
    };

    return p;
}

}

PropertyInfo sampleSetting()
{
    return textProperty (Kind::device, "sample", "Path of the audio file it plays, or none",
        [] (const Project& p, Ref ref)
        {
            const auto path = p.device (ref.number)->state[ids::sample].toString().toStdString();
            return path.empty() ? "none" : path;
        },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            auto& device = *t.project.device (ref.number);

            if (text == "none") device.state.removeProperty (ids::sample, &t.project.undo());
            else
            {
                const auto file = readFilePath (t, text);
                if (! file) return file.error();
                if (auto status = devices::checkSampleFile (*file); ! status) return status;
                device.state.setProperty (ids::sample, file->getFullPathName(), &t.project.undo());
            }

            rememberWhatPlays (t, device);
            return Ok {};
        });
}

namespace
{
/** The limit as it was written: 0.1f is slightly more than 0.1, which would then be refused. */
double exact (float limit)      { return juce::String (limit, 6).getDoubleValue(); }
}

PropertyInfo parameterProperty (Kind kind, const dsp::ParameterInfo& info)
{
    const ParameterAccess access { juce::String (info.storedId().data(), info.storedId().size()) };
    const std::string name (info.id), doc = std::string (info.name) + (info.description.empty() ? "" : ". " + std::string (info.description));

    const auto withAutomation = [&] (PropertyInfo p)
    {
        return info.automatable ? automatable (std::move (p), [access] (const Project& project, Ref ref) { return access.find (project, ref); }) : p;
    };

    if (! info.choices.empty())
        return withAutomation (choiceProperty (kind, name, doc, { info.choices.begin(), info.choices.end() },
                                               [access] (const Project& p, Ref ref) { return juce::roundToInt (access.get (p, ref)); },
                                               [access] (Transaction& t, Ref ref, int value) { access.set (t, ref, value); }));

    return withAutomation (numberProperty (kind, name, doc, { exact (info.min), exact (info.max), toUnit (info.unit) },
                           [access] (const Project& p, Ref ref) { return access.get (p, ref); },
                           [access] (Transaction& t, Ref ref, double value) { access.set (t, ref, value); }));
}

std::string helpForParameter (Kind kind, const dsp::ParameterInfo& info, const std::string& whatFixedOnesCant)
{
    const auto p = parameterProperty (kind, info);
    return p.name + " " + printRange (p) + " (" + (info.choices.empty() ? printNumber (info.defaultValue, p.unit) : p.choices[(std::size_t) info.defaultValue])
             + "): " + p.doc + (info.automatable ? "" : (p.doc.ends_with ('.') ? " Can't be " : ". Can't be ") + whatFixedOnesCant);
}

//==============================================================================
Result<DeviceRef> addDevice (Transaction& t, const DeviceAdd::Args& a, std::optional<int> place)
{
    auto& cache = t.project.edit().getPluginCache();
    const auto plugin = a.type.plugin ? cache.createNewPlugin (te::ExternalPlugin::xmlTypeName, *a.type.plugin)
                                      : cache.createNewPlugin (devices::DevicePlugin::createState (a.type.id));
    if (plugin == nullptr) return Error { "the device could not be created" };

    int index = place.value_or (usualPlace (t.project, a.on.ref, *plugin));
    te::Plugin* previous = nullptr;

    if (a.after)
    {
        previous = t.project.device (a.after->number);
        if (previous == nullptr) return noSuch (*a.after);
        if (channelOf (t.project, *previous) != a.on.ref) return Error { Ref (*a.after).toString() + " is not on " + a.on.ref.toString() };
        index = t.project.deviceListOf (a.on.ref)->indexOf (previous) + 1;
    }

    if (auto status = insertDevice (t, *plugin, a.on.ref, index); ! status) return status.error();
    if (previous != nullptr)
        if (auto status = checkPlace (t.project, a.on.ref, *plugin, *previous); ! status) return status.error();
    const auto ref = t.project.assignRef (plugin->state, Kind::device);
    t.added (ref);
    if (a.preset)
        if (auto status = PresetLoad::run (t, { { ref.number }, *a.preset }); ! status) return status.error();

    return DeviceRef { ref.number };
}

namespace
{
/** On a track that others send to, a reverb or an echo gives back only its own sound: the dry one is heard already. */
Status makeWetOnReturn (Transaction& t, Ref ref)
{
    const auto* device = dynamic_cast<const devices::DevicePlugin*> (t.project.device (ref.number));
    const auto channel = device != nullptr ? channelOf (t.project, *device) : Ref {};
    const auto* track = channel.kind == Kind::track ? t.project.track (channel.number) : nullptr;
    if (track == nullptr || device->type() == nullptr || device->type()->category != "Space" || device->parameter ("mix") == nullptr) return Ok {};
    if (kindOf (t.project, *track) != TrackKind::returns) return Ok {};

    const auto mix = findProperty (t.project, ref, "mix");
    return mix ? setProperty (t, ref, *mix, "100%") : Status (mix.error());
}
}

Result<DeviceRef> DeviceAdd::run (Transaction& t, const Args& a)
{
    const auto added = addDevice (t, a);
    if (added) if (const auto status = makeWetOnReturn (t, *added); ! status) return status.error();
    if (! added || a.preset) return added;
    if (const auto* device = dynamic_cast<const devices::DevicePlugin*> (t.project.device (added->number)); device != nullptr && dynamic_cast<const sampled::InstrumentDevice*> (device->processor()) != nullptr)
        t.notice (Ref (*added).toString() + " is silent until its sound is set; sound.list('piano') tells what there is");

    return added;
}

Result<Ok> DeviceMove::run (Transaction& t, const Args& a)
{
    const te::Plugin::Ptr device (t.project.device (a.device.number));
    if (device == nullptr) return noSuch (a.device);

    if (auto* send = dynamic_cast<te::AuxSendPlugin*> (device.get()))
    {
        if (a.after || ! a.on) return Error { "a send isn't in the chain; use on= to move it to another track, or set its pre" };
        const auto pre = findProperty (t.project, a.device, "pre")->get (t.project, a.device) == "on";
        if (auto status = placeSend (t, *send, a.on->ref, pre); ! status) return status;
        t.changed (a.device, "place");
        return Ok {};
    }

    if (a.after && a.after->number == a.device.number) return Error { "a device can't go behind itself" };

    auto channel = a.on ? a.on->ref : channelOf (t.project, *device);
    te::Plugin* previous = nullptr;

    if (a.after)
    {
        previous = t.project.device (a.after->number);
        if (previous == nullptr) return noSuch (*a.after);
        channel = channelOf (t.project, *previous);
        if (a.on && a.on->ref != channel) return Error { Ref (*a.after).toString() + " is not on " + a.on->ref.toString() };
    }

    if (t.project.deviceListOf (channel) == nullptr) return noSuch (channel);
    device->removeFromParent();
    if (auto status = insertDevice (t, *device, channel, previous != nullptr ? t.project.deviceListOf (channel)->indexOf (previous) + 1 : 0); ! status) return status;
    if (previous != nullptr)
        if (auto status = checkPlace (t.project, channel, *device, *previous); ! status) return status;
    t.changed (a.device, "place");
    return Ok {};
}

Result<DeviceRef> DeviceCopy::run (Transaction& t, const Args& a)
{
    auto* source = t.project.device (a.device.number);
    if (source == nullptr) return noSuch (a.device);

    source->flushPluginStateToValueTree();
    auto state = source->state.createCopy();
    te::EditItemID::remapIDs (state, nullptr, t.project.edit());
    state.removeProperty (ids::ref, nullptr);

    // The chain that came with a preset stays with the original.
    state.removeProperty (ids::presetChain, nullptr);
    state.removeProperty (ids::startsPresetChain, nullptr);

    const auto plugin = t.project.edit().getPluginCache().createNewPlugin (state);
    if (plugin == nullptr) return Error { "the device could not be copied" };

    const auto channel = a.on ? a.on->ref : channelOf (t.project, *source);
    const int index = a.on ? usualPlace (t.project, channel, *plugin) : t.project.deviceListOf (channel)->indexOf (source) + 1;
    auto* send = dynamic_cast<te::AuxSendPlugin*> (plugin.get());
    const auto placed = send != nullptr ? placeSend (t, *send, channel, findProperty (t.project, a.device, "pre")->get (t.project, a.device) == "on")
                                        : insertDevice (t, *plugin, channel, index);
    if (! placed) return placed.error();
    const auto ref = t.project.assignRef (plugin->state, Kind::device);
    t.added (ref);
    return DeviceRef { ref.number };
}

Result<Ok> DeviceDelete::run (Transaction& t, const Args& a)
{
    for (auto ref : a.devices)
    {
        auto* device = t.project.device (ref.number);
        if (device == nullptr) return noSuch (ref);
        t.removed (ref);
        device->deleteFromParent();
    }

    return Ok {};
}

//==============================================================================
Unit toUnit (dsp::Unit unit)
{
    switch (unit)
    {
        case dsp::Unit::percent:        return Unit::percent;
        case dsp::Unit::decibels:       return Unit::decibels;
        case dsp::Unit::hertz:          return Unit::hertz;
        case dsp::Unit::milliseconds:   return Unit::milliseconds;
        case dsp::Unit::seconds:        return Unit::seconds;
        case dsp::Unit::semitones:      return Unit::semitones;
        case dsp::Unit::cents:          return Unit::cents;
        case dsp::Unit::beats:          return Unit::beats;
        case dsp::Unit::ratio:          return Unit::ratio;
        case dsp::Unit::degrees:        return Unit::degrees;
        case dsp::Unit::none:           break;
    }

    return Unit::none;
}

std::vector<PropertyInfo> parameterProperties (const te::Plugin& plugin)
{
    if (dynamic_cast<const te::AuxSendPlugin*> (&plugin) != nullptr) return sendProperties();
    std::vector<PropertyInfo> result;

    if (auto* device = dynamic_cast<const devices::DevicePlugin*> (&plugin))
    {
        if (device->sampleLoader() != nullptr) result.push_back (sampleSetting());
        if (device->processor() != nullptr)
            for (std::size_t i = 0; i < device->processor()->data().size(); ++i) result.push_back (textSetting (device->processor()->data()[i], i));

        for (auto* p : device->parameters())
            if (p != device->bypassParameter()) result.push_back (parameterProperty (Kind::device, p->info));      // that one is "active"

        if (dynamic_cast<const sampled::InstrumentDevice*> (device->processor()) != nullptr)
            for (auto& p : result) p = withNotice (std::move (p));

        return result;
    }

    // A plugin can have thousands, so they are looked up one at a time. See findPluginProperty.
    if (dynamic_cast<const te::ExternalPlugin*> (&plugin) != nullptr) return result;

    for (auto* p : plugin.getAutomatableParameters())
    {
        const auto range = p->getValueRange();
        const ParameterAccess access { p->paramID };
        result.push_back (numberProperty (Kind::device, p->paramID.toStdString(), p->getParameterName().toStdString(), { range.getStart(), range.getEnd() },
                                          [access] (const Project& project, Ref ref) { return access.get (project, ref); },
                                          [access] (Transaction& t, Ref ref, double value) { access.set (t, ref, value); }));
    }

    return result;
}

bool isActive (const Project& p, Ref ref)
{
    auto* bypass = bypassOf (*p.device (ref.number));
    return bypass != nullptr ? bypass->getCurrentExplicitValue() < 0.5f : p.device (ref.number)->isEnabled();
}

std::string describeDevice (const Project& project, Ref ref)
{
    const auto& plugin = *project.device (ref.number);
    const auto* device = dynamic_cast<const devices::DevicePlugin*> (&plugin);
    std::string text = ref.toString() + " " + (device != nullptr && device->type() != nullptr ? std::string (device->type()->id)
                                                : dynamic_cast<const te::ExternalPlugin*> (&plugin) != nullptr ? "plugin" : quoteText (project.nameOf (ref)))
                         + " on=" + channelOf (project, plugin).toString();

    const auto* external = dynamic_cast<const te::ExternalPlugin*> (&plugin);
    if (external != nullptr) text += " " + quoteText (project.nameOf (ref)) + describePlugin (*external);
    if (! isActive (project, ref)) text += " active=off";
    if (const auto source = Registry::get().findProperty (Kind::device, "sidechain")->get (project, ref); source != "none") text += " sidechain=" + source;

    if (plugin.state.hasProperty (ids::presetName)) text += " preset=" + quoteText (plugin.state[ids::presetName].toString().toStdString());

    for (auto [name, id] : { std::pair ("bendRange", ids::bendRange), std::pair ("mpe", ids::sensesFingers) })
        if (plugin.state.hasProperty (id)) text += std::string (" ") + name + "=" + Registry::get().findProperty (Kind::device, name)->get (project, ref);

    if (external != nullptr) return text;
    int atDefault = 0;

    const auto texts = device != nullptr && device->processor() != nullptr ? device->processor()->data() : std::span<const dsp::DataInfo> {};

    for (std::size_t i = 0; i < texts.size(); ++i)
    {
        const auto current = device->dataText (i);
        if (current.empty()) { ++atDefault; continue; }
        text += " " + std::string (texts[i].id) + "=" + quoteUnlessWord (shortened (current));
        if (const auto error = device->dataError (i); ! error.empty()) text += " (not in use: " + error + ")";
    }

    for (auto& p : parameterProperties (plugin))
    {
        if (std::any_of (texts.begin(), texts.end(), [&] (auto& info) { return info.id == p.name; })) continue;
        const auto* parameter = device != nullptr ? device->parameter (p.name) : nullptr;
        if (parameter != nullptr && parameter->getCurrentExplicitValue() == parameter->info.defaultValue) ++atDefault;
        else if (const auto current = p.get (project, ref); p.name == "sample") text += current == "none" ? " no sample" : " sample=" + quoteText (current);
        else text += " " + p.name + "=" + current;
    }

    if (atDefault > 0) text += " (" + std::to_string (atDefault) + " more at default)";
    return device != nullptr ? text + describeUse (*device) : text;
}

bool isRepeat (std::string_view property)
{
    const auto dot = property.find ('.');
    if (dot == std::string_view::npos) return false;
    const auto digits = property.substr (0, dot).find_first_of ("0123456789");
    return digits != std::string_view::npos && property.substr (digits, dot - digits) != "1";
}

void addDeviceCommands (Registry& r)
{
    r.add<DeviceAdd>();
    r.add<DeviceSet>();
    r.add<DeviceMove>();
    r.add<DeviceCopy>();
    r.add<DeviceDelete>();
    r.add<DeviceConnect>();
    r.add<DeviceDisconnect>();
    r.add<DeviceAlgorithm>();
    r.add<DeviceSaveTable>();

    r.add (automatable (toggleProperty (Kind::device, "active", "Off bypasses the device",
        isActive,
        [] (Transaction& t, Ref ref, bool value)
        {
            auto& device = *t.project.device (ref.number);
            if (auto* bypass = bypassOf (device)) setParameter (t, *bypass, value ? 0.0f : 1.0f);
            else                                  device.state.setProperty (te::IDs::enabled, value, &t.project.undo());
        }),
        [] (const Project& p, Ref ref) { return bypassOf (*p.device (ref.number)); },
        [] (double bypass) { return 1.0 - bypass; }, [] (double active) { return 1.0 - active; }));

    const devices::NoteInput::Keyboard usual;

    r.add (onlyForInstruments (numberProperty (Kind::device, "bendRange", "How far a pitch wheel bends a built-in instrument", { 0, 96, Unit::semitones },
        [=] (const Project& p, Ref ref) { return (double) p.device (ref.number)->state.getProperty (ids::bendRange, usual.bendRange); },
        [] (Transaction& t, Ref ref, double value) { t.project.device (ref.number)->state.setProperty (ids::bendRange, value, &t.project.undo()); })));

    r.add (onlyForInstruments (toggleProperty (Kind::device, "mpe", "Every note bends on its own. For a built-in instrument: on for a keyboard that senses each finger and doesn't say so itself. For a plugin that understands MPE: on sends it slides, fine tuning and pan of single notes",
        [=] (const Project& p, Ref ref) { return (bool) p.device (ref.number)->state.getProperty (ids::sensesFingers, usual.sensesFingers); },
        [] (Transaction& t, Ref ref, bool value) { t.project.device (ref.number)->state.setProperty (ids::sensesFingers, value, &t.project.undo()); }), true));

    auto sidechain = textProperty (Kind::device, "sidechain", "Track that a compressor or similar device listens to, or none",
        [] (const Project& p, Ref ref) -> std::string
        {
            auto* source = te::findTrackForID (p.edit(), p.device (ref.number)->getSidechainSourceID());
            return source != nullptr ? Ref { Kind::track, Project::numberOf (source->state) }.toString() : "none";
        },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            auto& device = *t.project.device (ref.number);

            if (text == "none")
            {
                device.state.removeProperty (te::IDs::sidechainSourceID, &t.project.undo());
                return Ok {};
            }

            if (! device.canSidechain()) return Error { ref.toString() + " has no sidechain input" };
            const auto source = t.project.find (text, { Kind::track });
            if (! source) return source.error();
            auto* track = source->kind == Kind::track ? t.project.track (source->number) : nullptr;
            if (track == nullptr) return Error { "'" + text + "' is not a track" };


            device.state.setProperty (te::IDs::sidechainSourceID, track->itemID.toVar(), &t.project.undo());
            if (device.getNumWires() == 0) device.guessSidechainRouting();
            return checkForLoops (t.project);
        });
    sidechain.type = PropertyInfo::Type::object;
    r.add (std::move (sidechain));
}
}
