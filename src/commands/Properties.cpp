#include "Properties.h"
#include "base/OldNames.h"
#include "base/Text.h"
#include "commands/AudioCommands.h"
#include "commands/DeviceCommands.h"
#include "commands/ModulationCommands.h"
#include "commands/PluginCommands.h"
#include "model/Clips.h"

namespace daw::commands
{
namespace
{
Result<int> indexOfChoice (const std::vector<std::string>& choices, const std::string& text)
{
    for (std::size_t i = 0; i < choices.size(); ++i)
        if (juce::String (choices[i]).equalsIgnoreCase (juce::String (text)))
            return (int) i;

    if (const auto now = currentName (text); now != text)
        if (const auto index = indexOfChoice (choices, now)) return index;

    std::string list;
    for (auto& c : choices) list += (list.empty() ? "" : ", ") + c;
    return Error { "'" + text + "' is not one of " + list };
}
}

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
    PropertyInfo p { kind, std::move (name), std::move (doc), PropertyInfo::Type::choice, Unit::none, 0, 0, {}, {}, choices, {} };
    p.get = [get = std::move (get), choices] (const Project& project, Ref ref) { return choices[(std::size_t) juce::jlimit (0, (int) choices.size() - 1, get (project, ref))]; };

    p.set = [set = std::move (set), choices] (Transaction& t, Ref ref, const std::string& text) -> Status
    {
        const auto index = indexOfChoice (choices, text);
        if (! index) return index.error();
        set (t, ref, *index);
        return Ok {};
    };

    return p;
}

PropertyInfo automatable (PropertyInfo p, std::function<te::AutomatableParameter* (const Project&, Ref)> parameter,
                          std::function<double (double)> fromParameter, std::function<double (double)> toParameter)
{
    using Type = PropertyInfo::Type;
    AutomationInfo info { std::move (parameter), {}, {}, fromParameter && fromParameter (1) < fromParameter (0) };

    info.print = [type = p.type, unit = p.unit, choices = p.choices, fromParameter] (const te::AutomatableParameter&, float stored)
    {
        const double value = fromParameter ? fromParameter (stored) : stored;
        if (type == Type::toggle) return std::string (value > 0.5 ? "on" : "off");
        if (type == Type::choice) return choices.at ((std::size_t) juce::jlimit (0, (int) choices.size() - 1, juce::roundToInt (value)));
        return printNumber (value, unit);
    };

    info.read = [type = p.type, limits = Limits { p.min, p.max, p.unit }, choices = p.choices, toParameter] (const te::AutomatableParameter&, const std::string& text) -> Result<float>
    {
        double value = 0;

        if (type == Type::toggle)
        {
            if (text != "on" && text != "off") return Error { "'" + text + "' is not on or off" };
            value = text == "on" ? 1 : 0;
        }
        else if (type == Type::choice)
        {
            const auto index = indexOfChoice (choices, text);
            if (! index) return index.error();
            value = *index;
        }
        else
        {
            const auto number = parseNumber (text, limits.unit);
            if (! number) return number.error();
            if (auto status = detail::checkRange (*number, limits.min, limits.max, limits.unit); ! status) return status.error();
            value = *number;
        }

        return (float) (toParameter ? toParameter (value) : value);
    };

    p.automation = std::move (info);
    return p;
}

te::AutomatableParameter* parameterOf (const Project& project, Ref ref, const PropertyInfo& p)
{
    return p.automation ? p.automation->parameter (project, ref) : nullptr;
}

std::optional<PropertyInfo> propertyBehind (const Project& project, Ref ref, const te::AutomatableParameter& parameter)
{
    if (const auto* plugin = dynamic_cast<const te::ExternalPlugin*> (ref.kind == Kind::device ? project.device (ref.number) : nullptr))
        if (auto property = findPluginProperty (*plugin, parameter.paramID.toStdString())) return *property;

    for (auto& property : propertiesOf (project, ref))
        if (parameterOf (project, ref, property) == &parameter) return property;

    return {};
}

std::vector<PropertyInfo> propertiesOf (const Project& project, Ref ref)
{
    std::vector<PropertyInfo> result;
    for (auto& p : Registry::get().properties())
        if (p.kind == ref.kind) result.push_back (p);

    if (ref.kind == Kind::device)
        if (const auto* device = project.device (ref.number))
            for (auto& p : parameterProperties (*device)) result.push_back (std::move (p));

    if (ref.kind == Kind::modulator)
        for (auto& p : modulatorProperties (project, ref)) result.push_back (std::move (p));

    if (ref.kind == Kind::clip && clips::find (project, ref.number).audio != nullptr)
        result.insert (result.end(), audioClipProperties().begin(), audioClipProperties().end());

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

    if (const auto now = currentName (name); std::ranges::find (names, now) != names.end()) return findProperty (project, ref, now);

    if (ref.kind == Kind::clip && std::any_of (audioClipProperties().begin(), audioClipProperties().end(), [&] (auto& p) { return p.name == name; }))
        return Error { ref.toString() + " is a note clip; only audio clips have '" + std::string (name) + "'" };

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
        t.changed (ref, property.name, shortened (before), shortened (after));

    if (auto* parameter = parameterOf (t.project, ref, property); parameter != nullptr && parameter->hasAutomationPoints())
        t.notice (ref.toString() + "." + property.name + " is automated, so its curve is what you hear; automation.set changes that");

    return Ok {};
}
}
