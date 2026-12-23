#include "Properties.h"
#include "commands/DeviceCommands.h"
#include "commands/PluginCommands.h"

namespace daw::commands
{
PropertyInfo numberProperty (Kind kind, std::string name, std::string doc, Limits limits,
                             std::function<double (const Project&, Ref)> get, std::function<void (Transaction&, Ref, double)> set)
{
    PropertyInfo p { kind, std::move (name), std::move (doc), PropertyInfo::Type::number, limits.unit, limits.min, limits.max, {}, {} };
    p.get = [get = std::move (get), unit = limits.unit] (const Project& project, Ref ref) { return printNumber (get (project, ref), unit); };

    p.set = [set = std::move (set), limits] (Transaction& t, Ref ref, const std::string& text) -> Status
    {
        const auto value = parseNumber (text, limits.unit);
        if (! value) return value.error();
        if (auto status = detail::checkRange (*value, limits.min, limits.max, limits.unit); ! status) return status;
        set (t, ref, *value);
        return Ok {};
    };

    return p;
}

PropertyInfo toggleProperty (Kind kind, std::string name, std::string doc,
                             std::function<bool (const Project&, Ref)> get, std::function<void (Transaction&, Ref, bool)> set)
{
    PropertyInfo p { kind, std::move (name), std::move (doc), PropertyInfo::Type::toggle, Unit::none, 0, 0, {}, {} };
    p.get = [get = std::move (get)] (const Project& project, Ref ref) { return std::string (get (project, ref) ? "on" : "off"); };

    p.set = [set = std::move (set)] (Transaction& t, Ref ref, const std::string& text) -> Status
    {
        const auto value = ValueType<bool>::read ({ script::Expression::Type::word, text, {} }, { t.project, {} }, Unit::none);
        if (! value) return value.error();
        set (t, ref, *value);
        return Ok {};
    };

    return p;
}

PropertyInfo textProperty (Kind kind, std::string name, std::string doc,
                           std::function<std::string (const Project&, Ref)> get,
                           std::function<Status (Transaction&, Ref, const std::string&)> set)
{
    return { kind, std::move (name), std::move (doc), PropertyInfo::Type::text, Unit::none, 0, 0, std::move (get), std::move (set) };
}

PropertyInfo choiceProperty (Kind kind, std::string name, std::string doc, std::vector<std::string> choices,
                             std::function<int (const Project&, Ref)> get, std::function<void (Transaction&, Ref, int)> set)
{
    PropertyInfo p { kind, std::move (name), std::move (doc), PropertyInfo::Type::choice, Unit::none, 0, 0, {}, {}, choices };
    p.get = [get = std::move (get), choices] (const Project& project, Ref ref) { return choices.at ((std::size_t) get (project, ref)); };

    p.set = [set = std::move (set), choices] (Transaction& t, Ref ref, const std::string& text) -> Status
    {
        for (std::size_t i = 0; i < choices.size(); ++i)
            if (juce::String (choices[i]).equalsIgnoreCase (juce::String (text)))
            {
                set (t, ref, (int) i);
                return Ok {};
            }

        std::string list;
        for (auto& c : choices) list += (list.empty() ? "" : ", ") + c;
        return Error { "'" + text + "' is not one of " + list };
    };

    return p;
}

std::vector<PropertyInfo> propertiesOf (const Project& project, Ref ref)
{
    std::vector<PropertyInfo> result;
    for (auto& p : Registry::get().properties())
        if (p.kind == ref.kind) result.push_back (p);

    if (ref.kind == Kind::device)
        if (const auto* device = project.device (ref.number))
            for (auto& p : parameterProperties (*device)) result.push_back (std::move (p));

    return result;
}

Result<PropertyInfo> findProperty (const Project& project, Ref ref, std::string_view name)
{
    if (const auto* p = Registry::get().findProperty (ref.kind, name)) return *p;

    if (ref.kind == Kind::device)
        if (const auto* plugin = dynamic_cast<const te::ExternalPlugin*> (project.device (ref.number)))
            return findPluginProperty (*plugin, name);

    std::vector<std::string> names;

    for (auto& p : propertiesOf (project, ref))
    {
        if (p.name == name) return p;
        names.push_back (p.name);
    }

    auto message = ref.toString() + " has no '" + std::string (name) + "'";
    const auto suggestion = suggest (name, names);
    if (! suggestion.empty()) return Error { message + "." + suggestion };

    std::string list;
    for (auto& n : names) if (! isRepeat (n)) list += (list.empty() ? "; it has " : ", ") + n;
    return Error { message + list };
}

std::string printRange (const PropertyInfo& p)
{
    if (p.type == PropertyInfo::Type::toggle) return "on|off";
    if (p.type == PropertyInfo::Type::number) return p.min != p.max ? printNumber (p.min) + ".." + printNumber (p.max, p.unit) : "";

    std::string list;
    for (auto& c : p.choices) list += (list.empty() ? "" : "|") + c;
    return list;
}

Status setProperty (Transaction& t, Ref ref, const PropertyInfo& property, const std::string& value)
{
    if (! property.set)
        return Error { property.name + " can't be changed" };

    const auto before = property.get (t.project, ref);
    if (auto status = property.set (t, ref, value); ! status) return status;
    const auto after = property.get (t.project, ref);

    if (before != after)
        t.changed (ref, property.name, before, after);

    return Ok {};
}
}
