#include "NoteFilter.h"
#include "commands/Values.h"
#include "notation/Pitch.h"

namespace daw::commands
{
namespace
{
using notation::Note;
using Compare = std::function<bool (double, double)>;

struct Operator { std::string_view text; bool (*compare) (double, double); };

// Two-character operators first, so that "<=" isn't read as "<".
constexpr Operator operators[]
{
    { "<=", [] (double a, double b) { return a <= b; } },
    { ">=", [] (double a, double b) { return a >= b; } },
    { "!=", [] (double a, double b) { return a != b; } },
    { "<",  [] (double a, double b) { return a < b; } },
    { ">",  [] (double a, double b) { return a > b; } },
    { "=",  [] (double a, double b) { return a == b; } }
};

Result<NoteFilter> parseComparison (std::string_view field, bool (*compare) (double, double), std::string_view valueText, notation::Ticks bar)
{
    double value = 0;

    if (field == "beat" || field == "len")
    {
        const auto ticks = notation::parseTicks (valueText);
        if (! ticks) return Error { "'" + std::string (valueText) + "' is not a number of beats" };
        value = (double) *ticks;
    }
    else if (const auto pitch = notation::parsePitch (valueText); field == "pitch" && pitch)
    {
        value = *pitch;
    }
    else
    {
        const auto number = parseNumber (valueText, Unit::none);
        if (! number) return number.error();
        value = *number;
    }

    const auto make = [&] (std::function<double (const Note&)> get) -> NoteFilter
    {
        return [=, get = std::move (get)] (int, const Note& n) { return compare (get (n), value); };
    };

    if (field == "beat")    return make ([bar] (const Note& n) { return (double) (n.start % bar + notation::ticksPerBeat); });
    if (field == "bar")     return make ([bar] (const Note& n) { return (double) (n.start / bar + 1); });
    if (field == "len")     return make ([] (const Note& n) { return (double) n.length; });
    if (field == "vel")     return make ([] (const Note& n) { return (double) n.velocity; });
    if (field == "pitch")   return make ([] (const Note& n) { return (double) n.pitch; });
    if (field == "chance")  return make ([] (const Note& n) { return (double) n.chance; });
    if (field == "pan")     return make ([] (const Note& n) { return (double) n.pan; });
    return Error { "notes have no '" + std::string (field) + "'; use bar, beat, len, vel, pitch, chance or pan" };
}
}

Result<NoteFilter> parseNoteFilter (const std::string& text, const notation::NotesContext& context)
{
    std::vector<NoteFilter> conditions;

    for (auto part : juce::StringArray::fromTokens (juce::String (juce::CharPointer_UTF8 (text.c_str())), ",", "\"'"))
    {
        const auto condition = part.trim().toStdString();
        if (condition.empty()) continue;

        const auto op = std::find_if (std::begin (operators), std::end (operators), [&] (auto& o) { return condition.find (o.text) != std::string::npos; });

        if (op != std::end (operators))
        {
            const auto at = condition.find (op->text);
            const auto field = juce::String (condition.substr (0, at)).trim().toStdString();
            const auto value = juce::String (condition.substr (at + op->text.size())).trim().toStdString();
            auto filter = parseComparison (field, op->compare, value, context.ticksPerBar);
            if (! filter) return filter.error();
            conditions.push_back (std::move (*filter));
            continue;
        }

        if (condition == "slide") { conditions.push_back ([] (int, const Note& n) { return n.slide; }); continue; }
        if (condition == "mute")  { conditions.push_back ([] (int, const Note& n) { return n.mute; });  continue; }

        const auto name = juce::String (juce::CharPointer_UTF8 (condition.c_str())).unquoted();
        const auto lane = std::find_if (context.lanes.begin(), context.lanes.end(),
                                        [&] (auto& l) { return name.equalsIgnoreCase (juce::String (juce::CharPointer_UTF8 (l.name.c_str()))); });

        if (lane == context.lanes.end())
            return Error { "'" + condition + "' is neither a track here nor a condition such as vel<30" };

        conditions.push_back ([channel = lane->channel, pitch = lane->pitch, isPad = lane->isPad] (int c, const Note& n) { return c == channel && (! isPad || n.pitch == pitch); });
    }

    return NoteFilter { [conditions] (int channel, const Note& n)
    {
        return std::all_of (conditions.begin(), conditions.end(), [&] (auto& c) { return c (channel, n); });
    } };
}
}
