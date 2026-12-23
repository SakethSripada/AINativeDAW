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

/** Sets a property from its text form and records the change. */
Status setProperty (Transaction&, Ref, const PropertyInfo&, const std::string& value);
}
