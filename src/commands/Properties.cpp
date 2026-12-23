#include "Properties.h"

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
