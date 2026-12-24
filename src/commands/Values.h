#pragma once

#include "commands/Script.h"
#include "model/Project.h"
#include "notation/Notes.h"
#include <map>

/** Turning the text in a script into typed values, with errors that name the fix. */
namespace daw::commands
{
enum class Unit { none, decibels, hertz, milliseconds, seconds, percent, semitones, cents, degrees, ratio, beats, beatsPerMinute };

std::string_view unitSuffix (Unit);

/** Reads "-4", "-4dB", "1.2kHz" or "50%". A suffix of another unit is an error. */
Result<double> parseNumber (std::string_view, Unit);

/** Up to four significant decimals, with the unit. */
std::string printNumber (double, Unit = Unit::none);

/** Names given to new objects earlier in the script. */
using Bindings = std::map<std::string, Ref>;

struct Scope
{
    const Project& project;
    const Bindings& bindings;
    bool isChecking = false;            // refs made by earlier lines have a kind but don't exist yet
};

/** "4", "2.5" or "4bar". */
struct Beats
{
    notation::Ticks ticks = 0;          // with bars as they are at the start of the song
    int bars = 0;                       // how many, if it was given in whole ones

    /** The length from a place on, where a bar can have another meter. */
    notation::Ticks from (const notation::BarMap& map, notation::Ticks start) const     { return bars > 0 ? map.addBars (start, bars) - start : ticks; }
};

/** Notation, read once the lanes are known. Callers in C++ can give the notes themselves. */
struct Notes
{
    std::string text;
    std::optional<notation::ChannelNotes> values {};
};


struct BarRange { int first = 1, end = 2; };            // "3..5" is bars 3 and 4

/** Something that has notes: a pattern, or a clip that is the only one using its pattern. */
struct NoteSource { Ref ref; };

/** Something with a list of devices: a track, a group or the master. */
struct ChannelRef { Ref ref; };

/** A value that can be automated: d2.freq. */
struct PropertyRef { Ref ref; std::string name; };

/** A built-in instrument or effect by its id, or an installed plugin. */
struct DeviceTypeId
{
    std::string id;                                     // empty for a plugin
    std::optional<juce::PluginDescription> plugin {};
};

template <class T> struct ValueType;

#define DAW_VALUE_TYPE(Type, typeName)                                                  \
    template <> struct ValueType<Type>                                                  \
    {                                                                                   \
        static constexpr std::string_view name = typeName;                              \
        static Result<Type> read (const script::Expression&, const Scope&, Unit);       \
    };

DAW_VALUE_TYPE (double, "number")
DAW_VALUE_TYPE (int, "whole number")
DAW_VALUE_TYPE (bool, "on|off")
DAW_VALUE_TYPE (std::string, "text")
DAW_VALUE_TYPE (notation::Position, "position")
DAW_VALUE_TYPE (Beats, "length")
DAW_VALUE_TYPE (Notes, "notes")
DAW_VALUE_TYPE (BarRange, "bars")
DAW_VALUE_TYPE (NoteSource, "pattern|clip")
DAW_VALUE_TYPE (ChannelRef, "track|master")
DAW_VALUE_TYPE (PropertyRef, "object.property")
DAW_VALUE_TYPE (TrackRef, "track")
DAW_VALUE_TYPE (PatternRef, "pattern")
DAW_VALUE_TYPE (ClipRef, "clip")
DAW_VALUE_TYPE (DeviceRef, "device")
DAW_VALUE_TYPE (SectionRef, "section")
DAW_VALUE_TYPE (ModulatorRef, "modulator")
DAW_VALUE_TYPE (DeviceTypeId, "device type")
#undef DAW_VALUE_TYPE

template <class T> struct ValueType<std::vector<T>>
{
    static constexpr std::string_view name = ValueType<T>::name;

    static Result<std::vector<T>> read (const script::Expression& e, const Scope& scope, Unit unit)
    {
        std::vector<T> values;

        for (auto& item : e.type == script::Expression::Type::list ? e.items : std::vector { e })
        {
            auto value = ValueType<T>::read (item, scope, unit);
            if (! value) return value.error();
            values.push_back (std::move (*value));
        }

        if (values.empty()) return Error { "the list is empty" };
        return values;
    }
};

template <class T> struct IsList : std::false_type {};
template <class T> struct IsList<std::vector<T>> : std::true_type {};

/** Names only have to be unique among the wanted kinds; the result can still be of another. */
Result<Ref> readRef (const script::Expression&, const Scope&, std::initializer_list<Kind> wanted = {});

/** The candidates closest in spelling to a misspelled word, as "Did you mean a or b?", or nothing. */
std::string suggest (std::string_view word, const std::vector<std::string>& candidates);
}
