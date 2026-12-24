#include "ControllerCommands.h"
#include "base/Text.h"
#include "commands/Properties.h"
#include "devices/DevicePlugin.h"
#include "modulation/Modulator.h"

namespace daw::commands
{
namespace
{
const std::string masterName = "master.";

std::string ownerOf (const std::string& what)                 { return what.starts_with (masterName) ? "" : " of the track being worked on"; }
std::string nameOf (Ref ref, const std::string& property)      { return ref.toString() + "." + quoteUnlessWord (property); }

/** The value by the name that it is stored with, if it is one that a knob can move. */
Result<PropertyInfo> movable (const Project& project, const PropertyRef& value)
{
    auto property = findProperty (project, value.ref, value.name);
    if (! property) return property.error();
    if (parameterOf (project, value.ref, *property) == nullptr) return Error { nameOf (value.ref, property->name) + " can't be moved by a knob" };
    return property;
}

std::vector<modulation::Modulator*> macrosOn (const Project& project, Ref channel)
{
    std::vector<modulation::Modulator*> macros;
    for (auto* m : project.modulatorsOn (channel))
        if (auto* ours = dynamic_cast<modulation::Modulator*> (m); ours != nullptr && ours->type() == modulation::Type::macro) macros.push_back (ours);
    return macros;
}
}

Result<std::string> generalNameOf (const Project& project, Ref ref, const std::string& property)
{
    if (ref.kind == Kind::track)  return property;
    if (ref.kind == Kind::master) return masterName + property;

    if (ref.kind == Kind::device)
        if (const auto* device = dynamic_cast<const devices::DevicePlugin*> (project.device (ref.number))) return std::string (device->type()->id) + "." + property;

    if (ref.kind == Kind::modulator && property == "value")
        for (auto* track : project.tracks())
            for (int place = 0; auto* macro : macrosOn (project, { Kind::track, Project::numberOf (track->state) }))
                if (++place; Project::numberOf (macro->state) == ref.number) return "macro " + std::to_string (place);

    return Error { "other projects don't have " + ref.toString() + "; leave out everywhere=on" };
}

std::optional<PropertyRef> findGeneral (const Project& project, const std::string& what, Ref channel)
{
    if (const juce::String text (what); text.startsWith ("macro "))
    {
        const auto macros = macrosOn (project, channel);
        const auto place = (std::size_t) std::max (0, text.fromFirstOccurrenceOf (" ", false, false).getIntValue() - 1);
        return place < macros.size() ? std::optional (PropertyRef { { Kind::modulator, Project::numberOf (macros[place]->state) }, "value" }) : std::nullopt;
    }

    if (what.starts_with (masterName)) return PropertyRef { { Kind::master, 0 }, what.substr (masterName.size()) };

    const auto dot = what.find ('.');
    if (dot == std::string::npos) return PropertyRef { channel, what };

    for (auto* plugin : project.devicesOn (channel))
        if (const auto* device = dynamic_cast<const devices::DevicePlugin*> (plugin); device != nullptr && std::string (device->type()->id) == what.substr (0, dot))
            return PropertyRef { { Kind::device, Project::numberOf (device->state) }, what.substr (dot + 1) };

    return {};
}

Result<Ok> KnobConnect::run (Transaction& t, const Args& a)
{
    const auto property = movable (t.project, a.value);
    if (! property) return property.error();
    const controls::Knob knob { a.cc, a.channel.value_or (0) };

    if (! a.everywhere.value_or (false))
    {
        controls::connect (t.project, { knob, a.value.ref, property->name });
        t.changed (a.value.ref, property->name + " knob", {}, controls::describe (knob));
        return Ok {};
    }

    const auto what = generalNameOf (t.project, a.value.ref, property->name);
    if (! what) return what.error();
    t.whenDone ([&engine = t.project.edit().engine, knob, what = *what]
    {
        auto links = controls::generalLinks (engine);
        std::erase_if (links, [&] (auto& link) { return link.what == what; });
        links.push_back ({ knob, what });
        return controls::setGeneralLinks (engine, links);
    });

    t.notice (controls::describe (knob) + " moves " + *what + ownerOf (*what) + ", in all projects; undo doesn't take that back, knob.disconnect does");
    return Ok {};
}

Result<Ok> KnobDisconnect::run (Transaction& t, const Args& a)
{
    const auto property = movable (t.project, a.value);
    if (! property) return property.error();

    if (! a.everywhere.value_or (false))
    {
        const auto links = controls::linksOf (t.project);
        if (std::ranges::none_of (links, [&] (auto& link) { return link.target == a.value.ref && link.property == property->name; }))
            return Error { nameOf (a.value.ref, property->name) + " has no knob in this project" };
        controls::disconnect (t.project, a.value.ref, property->name);
        t.changed (a.value.ref, property->name + " knob");
        return Ok {};
    }

    const auto what = generalNameOf (t.project, a.value.ref, property->name);
    if (! what) return what.error();
    auto links = controls::generalLinks (t.project.edit().engine);
    if (std::erase_if (links, [&] (auto& link) { return link.what == *what; }) == 0) return Error { *what + " has no knob for all projects" };
    t.whenDone ([&engine = t.project.edit().engine, links] { return controls::setGeneralLinks (engine, links); });
    return Ok {};
}

std::string describeKnobs (const Project& project)
{
    std::string text;
    for (auto& link : controls::linksOf (project)) text += (text.empty() ? "" : "\n") + controls::describe (link.knob) + " " + nameOf (link.target, link.property);
    for (auto& link : controls::generalLinks (project.edit().engine)) text += (text.empty() ? "" : "\n") + controls::describe (link.knob) + " " + link.what + ownerOf (link.what) + ", in all projects";
    return text.empty() ? "none" : text;
}

void addControllerCommands (Registry& r)
{
    r.add<KnobConnect>();
    r.add<KnobDisconnect>();
}
}
