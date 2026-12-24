#include "Values.h"
#include "devices/Catalog.h"
#include "plugins/PluginLibrary.h"
#include "model/Patterns.h"
#include <charconv>
#include <cmath>

namespace daw::commands
{
namespace
{
struct Suffix { Unit unit; std::string_view text; double scale; };

constexpr Suffix suffixes[]
{
    { Unit::decibels, "db", 1 },    { Unit::hertz, "khz", 1000 },       { Unit::hertz, "hz", 1 },
    { Unit::hertz, "k", 1000 },     { Unit::milliseconds, "ms", 1 },    { Unit::milliseconds, "s", 1000 },
    { Unit::seconds, "ms", 0.001 }, { Unit::seconds, "s", 1 },          { Unit::percent, "%", 1 },
    { Unit::semitones, "st", 1 },   { Unit::beatsPerMinute, "bpm", 1 }, { Unit::cents, "ct", 1 },
    { Unit::degrees, "deg", 1 },    { Unit::ratio, ":1", 1 }
};

std::string lower (std::string_view text)
{
    std::string s (text);
    for (auto& c : s) c = (char) std::tolower ((unsigned char) c);
    return s;
}

int editDistance (std::string_view a, std::string_view b)
{
    std::vector<int> row (b.size() + 1);
    for (std::size_t j = 0; j <= b.size(); ++j) row[j] = (int) j;

    for (std::size_t i = 1; i <= a.size(); ++i)
    {
        int diagonal = std::exchange (row[0], (int) i);

        for (std::size_t j = 1; j <= b.size(); ++j)
        {
            const int substitution = diagonal + (a[i - 1] != b[j - 1]);
            diagonal = row[j];
            row[j] = std::min ({ row[j] + 1, row[j - 1] + 1, substitution });
        }
    }

    return row.back();
}

Error wrongKind (const script::Expression& e, Ref ref, std::string_view wanted)
{
    return { "'" + e.text + "' is a " + std::string (kindName (ref.kind)) + ", but this needs a " + std::string (wanted) };
}

template <class T>
Result<T> readRefOfKind (const script::Expression& e, const Scope& scope)
{
    const auto ref = readRef (e, scope, { T::kind });
    if (! ref) return ref.error();
    if (ref->kind != T::kind) return wrongKind (e, *ref, kindName (T::kind));
    return T { ref->number };
}
}

std::string_view unitSuffix (Unit unit)
{
    switch (unit)
    {
        case Unit::decibels:        return "dB";
        case Unit::hertz:           return "Hz";
        case Unit::milliseconds:    return "ms";
        case Unit::seconds:         return "s";
        case Unit::percent:         return "%";
        case Unit::semitones:       return "st";
        case Unit::cents:           return "ct";
        case Unit::degrees:         return "deg";
        case Unit::ratio:           return ":1";
        case Unit::beatsPerMinute:  return "bpm";
        case Unit::beats:
        case Unit::none:            break;
    }

    return {};
}

Result<double> parseNumber (std::string_view text, Unit unit)
{
    const auto fail = [&]
    {
        const auto suffix = std::string (unitSuffix (unit));
        return Error { "'" + std::string (text) + "' is not a number" + (suffix.empty() ? "" : " in " + suffix) };
    };

    auto digits = text;
    if (digits.starts_with ('+')) digits.remove_prefix (1);

    // The conversion follows the C locale: a decimal point, whatever the user's language.
    juce::String number (digits.data(), digits.size());
    const auto length = number.length() - number.trimCharactersAtStart ("-.0123456789").length();
    const auto numeric = number.substring (0, length);
    if (! numeric.containsAnyOf ("0123456789") || numeric.lastIndexOfChar ('-') > 0 || numeric.indexOfChar ('.') != numeric.lastIndexOfChar ('.'))
        return fail();

    const double value = numeric.getDoubleValue();
    const auto rest = lower (number.substring (length).trim().toStdString());
    if (rest.empty()) return value;

    for (auto& s : suffixes)
        if (s.unit == unit && s.text == rest)
            return value * s.scale;

    return fail();
}

std::string printNumber (double value, Unit unit)
{
    auto text = juce::String (std::abs (value) < 0.00005 ? 0.0 : value, 4);
    if (text.containsChar ('.')) text = text.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    return text.toStdString() + std::string (unitSuffix (unit));
}

std::string suggest (std::string_view word, const std::vector<std::string>& candidates)
{
    std::vector<std::pair<int, std::string>> ranked;
    const auto wanted = lower (word);

    for (auto& c : candidates)
    {
        const auto name = lower (c);
        const bool contains = wanted.size() >= 3 && (name.find (wanted) != std::string::npos || wanted.find (name) != std::string::npos);
        const int distance = contains ? 1 : editDistance (wanted, name);
        if (distance <= std::max<int> (2, (int) wanted.size() / 3)) ranked.emplace_back (distance, c);
    }

    std::stable_sort (ranked.begin(), ranked.end(), [] (auto& a, auto& b) { return a.first < b.first; });
    std::string text;
    for (std::size_t i = 0; i < std::min<std::size_t> (3, ranked.size()); ++i) text += (i == 0 ? "" : " or ") + ranked[i].second;
    return text.empty() ? text : " Did you mean " + text + "?";
}

Result<Ref> readRef (const script::Expression& e, const Scope& scope, std::initializer_list<Kind> wanted)
{
    if (e.type == script::Expression::Type::list)
        return Error { "expected one object, not a list" };

    if (e.type == script::Expression::Type::word)
        if (const auto bound = scope.bindings.find (e.text); bound != scope.bindings.end())
            return bound->second;

    return scope.project.find (e.text, wanted);
}

//==============================================================================
Result<double> ValueType<double>::read (const script::Expression& e, const Scope&, Unit unit)     { return parseNumber (e.text, unit); }

Result<int> ValueType<int>::read (const script::Expression& e, const Scope&, Unit unit)
{
    const auto value = parseNumber (e.text, unit);
    if (! value) return value.error();
    if (*value != std::round (*value) || std::abs (*value) > 1.0e9) return Error { "'" + e.text + "' is not a whole number" };
    return (int) *value;
}

Result<bool> ValueType<bool>::read (const script::Expression& e, const Scope&, Unit)
{
    const auto text = lower (e.text);
    if (text == "on" || text == "true" || text == "1" || text == "yes")  return true;
    if (text == "off" || text == "false" || text == "0" || text == "no") return false;
    return Error { "'" + e.text + "' is neither on nor off" };
}

Result<std::string> ValueType<std::string>::read (const script::Expression& e, const Scope&, Unit)
{
    if (e.type == script::Expression::Type::list) return Error { "expected text, not a list" };
    return e.text;
}

Result<notation::Position> ValueType<notation::Position>::read (const script::Expression& e, const Scope&, Unit)
{
    return notation::parsePosition (e.text);
}

Result<Beats> ValueType<Beats>::read (const script::Expression& e, const Scope& scope, Unit)
{
    std::string_view text = e.text;
    const bool inBars = text.ends_with ("bar") || text.ends_with ("bars");
    if (inBars) text = text.substr (0, text.rfind ("bar"));
    const auto ticks = notation::parseTicks (text);
    if (! ticks || *ticks <= 0) return Error { "'" + e.text + "' is not a length; write beats (4, 2.5) or bars (4bar)" };
    if (! inBars) return Beats { *ticks };
    return Beats { notation::scaled (*ticks, scope.project.ticksPerBar(), notation::ticksPerBeat),
                   *ticks % notation::ticksPerBeat == 0 ? (int) (*ticks / notation::ticksPerBeat) : 0 };
}

Result<Notes> ValueType<Notes>::read (const script::Expression& e, const Scope&, Unit)
{
    if (e.type != script::Expression::Type::text) return Error { "notes go in quotes, e.g. notes='1 2.5 | 1 3.75'" };
    return Notes { e.text };
}

Result<BarRange> ValueType<BarRange>::read (const script::Expression& e, const Scope&, Unit)
{
    const auto dots = e.text.find ("..");
    const auto first = notation::parsePosition (e.text.substr (0, dots));
    const auto end = dots == std::string::npos ? first : notation::parsePosition (e.text.substr (dots + 2));
    const bool whole = first && end && first->beat == notation::ticksPerBeat && end->beat == notation::ticksPerBeat;
    const BarRange range { whole ? first->bar : 0, whole ? end->bar + (dots == std::string::npos ? 1 : 0) : 0 };
    if (range.end <= range.first) return Error { "'" + e.text + "' is not a range of bars; write 3, or 3..5 for bars 3 and 4" };
    return range;
}

Result<NoteSource> ValueType<NoteSource>::read (const script::Expression& e, const Scope& scope, Unit)
{
    const auto ref = readRef (e, scope, { Kind::pattern, Kind::clip });
    if (! ref) return ref.error();
    if (ref->kind != Kind::pattern && ref->kind != Kind::clip) return wrongKind (e, *ref, "pattern or clip");
    return NoteSource { *ref };
}

Result<PropertyRef> ValueType<PropertyRef>::read (const script::Expression& e, const Scope& scope, Unit)
{
    // Names may contain dots, and so may properties: 'Kick 1.5.vol', d2.b1.freq.
    std::optional<Error> firstError;

    for (auto dot = e.text.find ('.'); dot != std::string::npos; dot = e.text.find ('.', dot + 1))
    {
        const auto ref = readRef ({ e.type, e.text.substr (0, dot), {} }, scope, { Kind::track, Kind::device, Kind::master, Kind::modulator });
        if (ref) return PropertyRef { *ref, e.text.substr (dot + 1) };
        if (! firstError) firstError = ref.error();
    }

    return firstError.value_or (Error { "expected an object and one of its values, such as d2.freq or t1.vol" });
}

Result<ChannelRef> ValueType<ChannelRef>::read (const script::Expression& e, const Scope& scope, Unit)
{
    const auto ref = readRef (e, scope, { Kind::track, Kind::master });
    if (! ref) return ref.error();
    if (ref->kind != Kind::track && ref->kind != Kind::master) return wrongKind (e, *ref, "track or master");
    return ChannelRef { *ref };
}

Result<TrackRef>   ValueType<TrackRef>::read   (const script::Expression& e, const Scope& s, Unit) { return readRefOfKind<TrackRef> (e, s); }
Result<PatternRef> ValueType<PatternRef>::read (const script::Expression& e, const Scope& s, Unit) { return readRefOfKind<PatternRef> (e, s); }
Result<ClipRef>    ValueType<ClipRef>::read    (const script::Expression& e, const Scope& s, Unit) { return readRefOfKind<ClipRef> (e, s); }
Result<DeviceRef>  ValueType<DeviceRef>::read  (const script::Expression& e, const Scope& s, Unit) { return readRefOfKind<DeviceRef> (e, s); }

Result<SectionRef> ValueType<SectionRef>::read (const script::Expression& e, const Scope& s, Unit) { return readRefOfKind<SectionRef> (e, s); }
Result<ModulatorRef> ValueType<ModulatorRef>::read (const script::Expression& e, const Scope& s, Unit) { return readRefOfKind<ModulatorRef> (e, s); }

Result<DeviceTypeId> ValueType<DeviceTypeId>::read (const script::Expression& e, const Scope& scope, Unit)
{
    if (const auto* type = devices::findTypeByName (e.text)) return DeviceTypeId { std::string (type->id) };

    auto plugin = plugins::PluginLibrary::of (scope.project.edit().engine).find (e.text);
    if (plugin) return DeviceTypeId { {}, std::move (*plugin) };

    std::string list;
    for (auto* type : devices::findTypesFor (e.text)) list += (list.empty() ? "" : ", ") + std::string (type->id);
    if (! list.empty()) return Error { plugin.error().message + ", nor a built-in device; " + list + (list.find (',') == std::string::npos ? " does" : " do") + " this, see help('" + e.text + "')" };

    for (auto& type : devices::catalog()) list += (list.empty() ? "" : ", ") + std::string (type.id);
    return Error { plugin.error().message + ", nor a built-in device; those are " + list };
}
}
