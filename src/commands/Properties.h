#pragma once

#include "commands/Registry.h"

/** Shorthand for declaring properties. */
namespace daw::commands
{
struct Limits { double min = 0, max = 0; Unit unit = Unit::none; };

PropertyInfo numberProperty (Kind, std::string name, std::string doc, Limits,
                             std::function<double (const Project&, Ref)> get,
                             std::function<void (Transaction&, Ref, double)> set);

PropertyInfo toggleProperty (Kind, std::string name, std::string doc,
                             std::function<bool (const Project&, Ref)> get,
                             std::function<void (Transaction&, Ref, bool)> set);

PropertyInfo textProperty (Kind, std::string name, std::string doc,
                           std::function<std::string (const Project&, Ref)> get,
                           std::function<Status (Transaction&, Ref, const std::string&)> set);

PropertyInfo choiceProperty (Kind, std::string name, std::string doc, std::vector<std::string> choices,
                             std::function<int (const Project&, Ref)> get,
                             std::function<void (Transaction&, Ref, int)> set);

/** Every property of an existing object, including a device's own parameters. */
std::vector<PropertyInfo> propertiesOf (const Project&, Ref);
Result<PropertyInfo> findProperty (const Project&, Ref, std::string_view name);

/** "min..max" with units, or the choices. */
std::string printRange (const PropertyInfo&);

/** Sets a property from its text form and records the change. */
Status setProperty (Transaction&, Ref, const PropertyInfo&, const std::string& value);
}
