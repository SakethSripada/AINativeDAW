#include "ScriptRunner.h"
#include "commands/Properties.h"
#include "commands/Selection.h"

namespace daw::commands
{
namespace
{
Error atLine (const script::Statement& s, const std::string& message)
{
    return { "line " + std::to_string (s.line) + ": " + message };
}

bool hasPassed (const Deadline& deadline)       { return deadline && std::chrono::steady_clock::now() >= *deadline; }
Error tooLong (const script::Statement& s)      { return atLine (s, "the script takes too long; send it in smaller parts"); }

Result<const CommandInfo*> commandFor (const script::Statement& s)
{
    if (auto* command = Registry::get().findCommand (s.command)) return command;

    std::vector<std::string> names;
    for (auto& c : Registry::get().commands()) names.push_back (c.id);
    return Error { "there is no command '" + s.command + "'." + suggest (s.command, names) };
}

/** The objects an assignment applies to. */
Result<std::vector<Ref>> targetsOf (const script::Statement& s, const Scope& scope)
{
    if (s.target.isSelection)
        return select (scope.project, s.target.object, s.target.filter);

    const auto ref = readRef ({ script::Expression::Type::word, s.target.object, {} }, scope);
    if (! ref) return ref.error();
    return std::vector { *ref };
}

/** False only when it is certain: what a device or clip made earlier in the script has
    isn't known until it exists. */
bool canHave (const Project& project, Ref ref, const std::string& property)
{
    return ((ref.kind == Kind::device || ref.kind == Kind::clip || ref.kind == Kind::modulator) && ref.number == 0) || findProperty (project, ref, property);
}

Result<std::string> combine (const PropertyInfo& property, const std::string& current, char operation, const std::string& operand)
{
    if (operation == '=') return operand;
    if (property.type != PropertyInfo::Type::number) return Error { property.name + " can only be set with =" };

    const auto before = parseNumber (current, property.unit);
    const auto change = parseNumber (operand, operation == '*' ? Unit::none : property.unit);
    if (! before) return before.error();
    if (! change) return change.error();

    const double value = operation == '+' ? *before + *change : operation == '-' ? *before - *change : *before * *change;
    return printNumber (value, property.unit);
}

Status assign (Transaction& t, const script::Statement& s, const Bindings& bindings)
{
    const auto targets = targetsOf (s, { t.project, bindings });
    if (! targets) return targets.error();

    for (auto ref : *targets)
    {
        const auto property = findProperty (t.project, ref, s.target.property);
        if (! property) return property.error();
        auto operand = s.value.text;

        if (property->type == PropertyInfo::Type::object && s.value.type == script::Expression::Type::word)
            if (const auto bound = bindings.find (operand); bound != bindings.end()) operand = bound->second.toString();

        const auto value = combine (*property, property->get (t.project, ref), s.operation, operand);
        if (! value) return value.error();

        if (auto status = setProperty (t, ref, *property, *value); ! status)
            return Error { ref.toString() + "." + property->name + ": " + status.error().message };
    }

    return Ok {};
}
}

Status checkScript (const Project& project, const std::vector<script::Statement>& statements, Deadline deadline)
{
    Bindings bindings;
    std::string errors;
    int count = 0;

    const auto report = [&] (const script::Statement& s, const std::string& message)
    {
        if (++count <= 10) errors += (errors.empty() ? "" : "\n") + atLine (s, message).message;
    };

    for (auto& s : statements)
    {
        if (hasPassed (deadline)) return tooLong (s);
        const Scope scope { project, bindings, true };

        if (s.type == script::Statement::Type::assignment)
        {
            if (const auto targets = targetsOf (s, scope); ! targets)
                report (s, targets.error().message);
            else if (! targets->empty() && ! canHave (project, targets->front(), s.target.property))
                report (s, findProperty (project, targets->front(), s.target.property).error().message);

            continue;
        }

        const auto command = commandFor (s);
        if (! command) { report (s, command.error().message); continue; }

        if (const auto status = (*command)->check (s.arguments, scope); ! status)
            report (s, s.command + ": " + status.error().message);

        if (! s.binding.empty())
        {
            if (Ref::parse (s.binding))        report (s, "'" + s.binding + "' looks like a ref; use another name");
            else if ((*command)->result)       bindings[s.binding] = { *(*command)->result, 0 };
            else                               report (s, s.command + " returns nothing to name '" + s.binding + "'");
        }
    }

    if (count > 10) errors += "\nand " + std::to_string (count - 10) + " more";
    if (count > 0) return Error { errors };
    return Ok {};
}

Status runScript (Transaction& t, const std::vector<script::Statement>& statements, Bindings& bindings, Deadline deadline)
{
    for (auto& s : statements)
    {
        if (hasPassed (deadline)) return tooLong (s);
        t.part = s.group;

        if (s.type == script::Statement::Type::assignment)
        {
            if (const auto status = assign (t, s, bindings); ! status) return atLine (s, status.error().message);
            continue;
        }

        const auto command = commandFor (s);
        if (! command) return atLine (s, command.error().message);
        const auto result = (*command)->run (t, s.arguments, { t.project, bindings });
        if (! result) return atLine (s, s.command + ": " + result.error().message);
        if (! s.binding.empty() && *result) bindings[s.binding] = **result;
    }

    return Ok {};
}
}
