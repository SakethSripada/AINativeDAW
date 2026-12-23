#include "Selection.h"
#include "commands/Properties.h"
#include "model/Clips.h"

namespace daw::commands
{
namespace
{
struct Condition
{
    std::string property, operation, value;
};

Result<std::vector<Condition>> parseConditions (const std::string& filter)
{
    std::vector<Condition> conditions;

    for (auto part : juce::StringArray::fromTokens (juce::String (juce::CharPointer_UTF8 (filter.c_str())), ",", "\"'"))
    {
        part = part.trim();
        if (part.isEmpty()) continue;
        const int at = part.indexOfAnyOf ("=!<>~");
        if (at <= 0) return Error { "'" + part.toStdString() + "' is not a condition; write name~'hat' or vol>-6" };
        const int length = at + 1 < part.length() && part[at + 1] == '=' ? 2 : 1;
        conditions.push_back ({ part.substring (0, at).trim().toStdString(), part.substring (at, at + length).toStdString(),
                                part.substring (at + length).trim().unquoted().toStdString() });
    }

    return conditions;
}

Result<bool> matches (const Project& project, Ref ref, const Condition& c)
{
    const auto property = findProperty (project, ref, c.property);

    if (! property)
    {
        // Devices and audio clips have properties of their own, so not having one is just not a match.
        if (ref.kind == Kind::device || ref.kind == Kind::clip) return false;
        return property.error();
    }

    const auto actual = property->get (project, ref);

    if (c.operation == "~")
        return juce::String (juce::CharPointer_UTF8 (actual.c_str())).containsIgnoreCase (juce::String (juce::CharPointer_UTF8 (c.value.c_str())));

    int order = 0;

    if (property->type == PropertyInfo::Type::number)
    {
        const auto a = parseNumber (actual, property->unit), b = parseNumber (c.value, property->unit);
        if (! b) return b.error();
        order = *a < *b ? -1 : *a > *b ? 1 : 0;
    }
    else
    {
        order = juce::String (juce::CharPointer_UTF8 (actual.c_str())).compareIgnoreCase (juce::String (juce::CharPointer_UTF8 (c.value.c_str())));
    }

    if (c.operation == "=" || c.operation == "==") return order == 0;
    if (c.operation == "!=") return order != 0;
    if (c.operation == "<")  return order < 0;
    if (c.operation == ">")  return order > 0;
    if (c.operation == "<=") return order <= 0;
    if (c.operation == ">=") return order >= 0;
    return Error { "'" + c.operation + "' is not a comparison" };
}
}

Result<std::vector<Ref>> select (const Project& project, const std::string& kind, const std::string& filter)
{
    std::vector<Ref> candidates;

    if (kind == "tracks")
        for (auto* t : project.tracks()) candidates.push_back ({ Kind::track, Project::numberOf (t->state) });
    else if (kind == "patterns")
        for (auto& p : patterns::all (project)) candidates.push_back ({ Kind::pattern, Project::numberOf (p) });
    else if (kind == "clips")
        for (auto& c : clips::all (project)) candidates.push_back ({ Kind::clip, c.number });
    else if (kind == "devices")
        for (auto* t : project.tracks())
            for (auto* d : project.devicesOn ({ Kind::track, Project::numberOf (t->state) }))
                candidates.push_back ({ Kind::device, Project::numberOf (d->state) });
    else
        return Error { "'" + kind + "' can't be filtered; use tracks, patterns, clips or devices" };

    const auto conditions = parseConditions (filter);
    if (! conditions) return conditions.error();
    std::vector<Ref> result;

    for (auto ref : candidates)
    {
        bool isMatch = true;

        for (auto& c : *conditions)
        {
            const auto match = matches (project, ref, c);
            if (! match) return match.error();
            isMatch = isMatch && *match;
        }

        if (isMatch) result.push_back (ref);
    }

    return result;
}
}
