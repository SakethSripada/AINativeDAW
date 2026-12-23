#include "DeviceCommands.h"
#include "base/Text.h"
#include "commands/Properties.h"
#include "PluginCommands.h"
#include "PresetCommands.h"
#include "devices/DevicePlugin.h"
#include <set>

namespace daw::commands
{
namespace
{
Error noSuch (Ref ref)      { return { "there is no " + ref.toString() }; }

/** Every track whose sound reaches this one: the tracks in a group, and sidechain sources. */
void collectSources (const Project& project, te::Track& track, std::set<te::Track*>& found)
{
    if (! found.insert (&track).second) return;

    for (auto* child : track.getAllSubTracks (false))
        if (dynamic_cast<te::AudioTrack*> (child) != nullptr || Project::isGroup (*child)) collectSources (project, *child, found);

    for (auto* plugin : track.pluginList)
        if (auto* source = te::findTrackForID (project.edit(), plugin->getSidechainSourceID()))
            collectSources (project, *source, found);
}

/** Whether listening to `source` from `target` would make a loop. No track hears the master, so it can't. */
bool feedsBack (const Project& project, te::Track& source, te::Track* target)
{
    std::set<te::Track*> sources;
    collectSources (project, source, sources);
    return sources.count (target) > 0;
}

Ref channelOf (const Project& project, const te::Plugin& device)
{
    auto* track = device.getOwnerTrack();
    if (track == nullptr || track == project.edit().getMasterTrack()) return { Kind::master };
    return { Kind::track, Project::numberOf (track->state) };
}

/** Puts a device into a list and checks that the place makes sense for it. */
Status insert (Transaction& t, te::Plugin& device, Ref channel, int index)
{
    auto* list = t.project.deviceListOf (channel);
    if (list == nullptr) return noSuch (channel);

    if (device.isSynth() && (channel.kind == Kind::master || Project::isGroup (*t.project.track (channel.number))))
        return Error { "an instrument needs a track; " + channel.toString() + " only takes effects" };

    if (auto* source = te::findTrackForID (t.project.edit(), device.getSidechainSourceID()))
        if (feedsBack (t.project, *source, t.project.track (channel.number)))
            return Error { "its sidechain would make a feedback loop on " + channel.toString() };

    list->insertPlugin (te::Plugin::Ptr (&device), index, nullptr);
    if (list->indexOf (&device) < 0) return Error { channel.toString() + " can't take more devices" };
    return Ok {};
}

int endOf (const Project& project, Ref channel, bool instrumentsOnly)
{
    int index = 0;
    for (auto* d : project.devicesOn (channel))
        if (! instrumentsOnly || d->isSynth()) index = project.deviceListOf (channel)->indexOf (d) + 1;
    return index;
}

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

/** Looks the parameter up each time, because undo can replace the device object. */
struct ParameterAccess
{
    juce::String id;

    te::AutomatableParameter* find (const Project& p, Ref ref) const
    {
        auto* device = p.device (ref.number);
        return device != nullptr ? device->getAutomatableParameterByID (id).get() : nullptr;
    }

    double get (const Project& p, Ref ref) const                    { auto* a = find (p, ref); return a != nullptr ? (double) a->getCurrentExplicitValue() : 0.0; }
    void set (Transaction& t, Ref ref, double value) const          { if (auto* a = find (t.project, ref)) setParameter (t, *a, (float) value); }
};

te::AutomatableParameter* bypassOf (te::Plugin& plugin)
{
    auto* device = dynamic_cast<devices::DevicePlugin*> (&plugin);
    return device != nullptr ? device->bypassParameter() : nullptr;
}

PropertyInfo sampleProperty()
{
    return textProperty (Kind::device, "sample", "Path of the audio file it plays, or none",
        [] (const Project& p, Ref ref)
        {
            const auto path = p.device (ref.number)->state[ids::sample].toString().toStdString();
            return path.empty() ? "none" : path;
        },
        [] (Transaction& t, Ref ref, const std::string& text) -> Status
        {
            auto& state = t.project.device (ref.number)->state;

            if (text == "none")
            {
                state.removeProperty (ids::sample, &t.project.undo());
                return Ok {};
            }

            const juce::String path (juce::CharPointer_UTF8 (text.c_str()));
            if (! juce::File::isAbsolutePath (path)) return Error { "write the whole path, starting at the root" };

            // Asked first, so that the answer doesn't tell whether the file exists.
            const juce::File file (path);
            if (t.mayUseFile && ! t.mayUseFile (file)) return Error { "agents may not use files there; the user can allow the folder" };
            if (auto status = devices::checkSampleFile (file); ! status) return status;
            state.setProperty (ids::sample, path, &t.project.undo());
            return Ok {};
        });
}

/** The limit as it was written: 0.1f is slightly more than 0.1, which would then be refused. */
double exact (float limit)      { return juce::String (limit, 6).getDoubleValue(); }

PropertyInfo describe (const dsp::ParameterInfo& info)
{
    const ParameterAccess access { juce::String (info.id.data(), info.id.size()) };
    const std::string name (info.id), doc = std::string (info.name) + (info.description.empty() ? "" : ". " + std::string (info.description));

    if (! info.choices.empty())
        return choiceProperty (Kind::device, name, doc, { info.choices.begin(), info.choices.end() },
                               [access] (const Project& p, Ref ref) { return juce::roundToInt (access.get (p, ref)); },
                               [access] (Transaction& t, Ref ref, int value) { access.set (t, ref, value); });

    return numberProperty (Kind::device, name, doc, { exact (info.min), exact (info.max), toUnit (info.unit) },
                           [access] (const Project& p, Ref ref) { return access.get (p, ref); },
                           [access] (Transaction& t, Ref ref, double value) { access.set (t, ref, value); });
}
}

//==============================================================================
Result<DeviceRef> DeviceAdd::run (Transaction& t, const Args& a)
{
    auto& cache = t.project.edit().getPluginCache();
    const auto plugin = a.type.plugin ? cache.createNewPlugin (te::ExternalPlugin::xmlTypeName, *a.type.plugin)
                                      : cache.createNewPlugin (devices::DevicePlugin::createState (a.type.id));
    if (plugin == nullptr) return Error { "the device could not be created" };

    int index = endOf (t.project, a.on.ref, plugin->isSynth());

    if (a.after)
    {
        auto* previous = t.project.device (a.after->number);
        if (previous == nullptr) return noSuch (*a.after);
        if (channelOf (t.project, *previous) != a.on.ref) return Error { Ref (*a.after).toString() + " is not on " + a.on.ref.toString() };
        index = t.project.deviceListOf (a.on.ref)->indexOf (previous) + 1;
    }

    if (auto status = insert (t, *plugin, a.on.ref, index); ! status) return status.error();
    const auto ref = t.project.assignRef (plugin->state, Kind::device);
    t.added (ref);
    if (a.preset)
        if (auto status = PresetLoad::run (t, { { ref.number }, *a.preset }); ! status) return status.error();

    return DeviceRef { ref.number };
}

Result<Ok> DeviceMove::run (Transaction& t, const Args& a)
{
    const te::Plugin::Ptr device (t.project.device (a.device.number));
    if (device == nullptr) return noSuch (a.device);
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
    if (auto status = insert (t, *device, channel, previous != nullptr ? t.project.deviceListOf (channel)->indexOf (previous) + 1 : 0); ! status) return status;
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

    const auto plugin = t.project.edit().getPluginCache().createNewPlugin (state);
    if (plugin == nullptr) return Error { "the device could not be copied" };

    const auto channel = a.on ? a.on->ref : channelOf (t.project, *source);
    const int index = a.on ? endOf (t.project, channel, plugin->isSynth()) : t.project.deviceListOf (channel)->indexOf (source) + 1;
    if (auto status = insert (t, *plugin, channel, index); ! status) return status.error();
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
std::vector<PropertyInfo> parameterProperties (const te::Plugin& plugin)
{
    std::vector<PropertyInfo> result;

    if (auto* device = dynamic_cast<const devices::DevicePlugin*> (&plugin))
    {
        if (device->sampleLoader() != nullptr) result.push_back (sampleProperty());
        for (auto* p : device->parameters())
            if (p != device->bypassParameter()) result.push_back (describe (p->info));      // that one is "active"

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

std::string describeDevice (const Project& project, Ref ref)
{
    const auto& plugin = *project.device (ref.number);
    const auto* device = dynamic_cast<const devices::DevicePlugin*> (&plugin);
    std::string text = ref.toString() + " " + (device != nullptr && device->type() != nullptr ? std::string (device->type()->id)
                                                : dynamic_cast<const te::ExternalPlugin*> (&plugin) != nullptr ? "plugin" : quoteText (project.nameOf (ref)))
                         + " on=" + channelOf (project, plugin).toString();

    const auto* external = dynamic_cast<const te::ExternalPlugin*> (&plugin);
    if (external != nullptr) text += " " + quoteText (project.nameOf (ref)) + describePlugin (*external);
    if (! plugin.isEnabled()) text += " active=off";
    if (const auto source = Registry::get().findProperty (Kind::device, "sidechain")->get (project, ref); source != "none") text += " sidechain=" + source;

    if (external != nullptr) return text;
    int atDefault = 0;

    for (auto& p : parameterProperties (plugin))
    {
        const auto* parameter = device != nullptr ? dynamic_cast<devices::DeviceParameter*> (plugin.getAutomatableParameterByID (p.name).get()) : nullptr;
        if (parameter != nullptr && parameter->getCurrentExplicitValue() == parameter->info.defaultValue) ++atDefault;
        else if (const auto current = p.get (project, ref); p.name == "sample") text += current == "none" ? " no sample" : " sample=" + quoteText (current);
        else text += " " + p.name + "=" + current;
    }

    if (atDefault > 0) text += " (" + std::to_string (atDefault) + " more at default)";
    return text;
}

bool isRepeat (std::string_view property)
{
    const auto dot = property.find ('.');
    if (dot == std::string_view::npos) return false;
    const auto digits = property.substr (0, dot).find_first_of ("0123456789");
    return digits != std::string_view::npos && property.substr (digits, dot - digits) != "1";
}

std::string helpForDevice (const std::string& topic)
{
    std::string text;

    if (topic == "devices")
    {
        for (auto& type : devices::catalog())
            text += (text.empty() ? "" : "\n") + std::string (type.id) + (type.create()->isInstrument() ? " (instrument)" : "") + ": " + std::string (type.description);
        return text + "\nInstalled plugins can be added by name too; read(\"plugins('reverb')\") finds them";
    }

    const auto* type = devices::findTypeByName (topic);
    if (type == nullptr) return {};

    const auto device = type->create();
    text = std::string (type->id) + ": " + std::string (type->description);

    if (type->prepareSample != nullptr) text += "\n  sample: " + sampleProperty().doc;

    for (auto& info : device->parameters())
    {
        const auto p = describe (info);
        if (isRepeat (p.name) || p.name == devices::bypassId) continue;          // "active" is the way to bypass
        text += "\n  " + p.name + " " + printRange (p) + " (" + (info.choices.empty() ? printNumber (info.defaultValue, p.unit) : p.choices[(std::size_t) info.defaultValue])
                  + "): " + p.doc + (info.automatable ? "" : ". Can't be automated");
    }

    if (const auto last = device->parameters().empty() ? std::string_view() : device->parameters().back().id; isRepeat (last))
        text += "\n  The rest are the same up to " + std::string (last.substr (0, last.find ('.')));

    if (const auto names = presetNames (type->id); ! names.empty()) text += "\npresets: " + names;
    return text;
}

void addDeviceCommands (Registry& r)
{
    r.add<DeviceAdd>();
    r.add<DeviceMove>();
    r.add<DeviceCopy>();
    r.add<DeviceDelete>();

    r.add (toggleProperty (Kind::device, "active", "Off bypasses the device",
        [] (const Project& p, Ref ref)
        {
            auto* bypass = bypassOf (*p.device (ref.number));
            return bypass != nullptr ? bypass->getCurrentExplicitValue() < 0.5f : p.device (ref.number)->isEnabled();
        },
        [] (Transaction& t, Ref ref, bool value)
        {
            auto& device = *t.project.device (ref.number);
            if (auto* bypass = bypassOf (device)) setParameter (t, *bypass, value ? 0.0f : 1.0f);
            else                                  device.state.setProperty (te::IDs::enabled, value, &t.project.undo());
        }));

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

            const auto channel = channelOf (t.project, device);
            if (channel.kind == Kind::track && feedsBack (t.project, *track, t.project.track (channel.number)))
                return Error { source->toString() + " already hears " + channel.toString() + ", so this would feed back" };

            device.state.setProperty (te::IDs::sidechainSourceID, track->itemID.toVar(), &t.project.undo());
            if (device.getNumWires() == 0) device.guessSidechainRouting();
            return Ok {};
        });
    sidechain.type = PropertyInfo::Type::object;
    r.add (std::move (sidechain));
}
}
