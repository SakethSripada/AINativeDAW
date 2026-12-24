#include "PluginParameters.h"
#include <ranges>

namespace daw::plugins
{
namespace
{
juce::String toString (std::string_view text)       { return juce::String (juce::CharPointer_UTF8 (std::string (text).c_str())); }

juce::String textAt (juce::AudioProcessorParameter& p, float position)
{
    const auto text = p.getText (position, 128).trim(), label = p.getLabel().trim();
    return label.isEmpty() || text.endsWithIgnoreCase (label) ? text : text + " " + label;
}

/** Plugins often print more digits than mean anything: "-6.0000000 dB" becomes "-6 dB". */
juce::String shortened (const juce::String& text)
{
    const auto number = text.initialSectionContainingOnly ("+-.0123456789");
    if (number.fromFirstOccurrenceOf (".", false, false).length() <= 3) return text;

    // A default of 0 dB often comes back as "-0.000001 dB".
    const double exact = number.getDoubleValue(), value = std::abs (exact) < 5.0e-5 ? 0.0 : exact;
    const int digitsBefore = std::abs (value) < 1.0e-9 ? 1 : (int) std::floor (std::log10 (std::abs (value))) + 1;
    const int decimals = juce::jlimit (0, 6, 4 - digitsBefore);
    auto shorter = juce::String (value, decimals);
    if (shorter.containsChar ('.')) shorter = shorter.trimCharactersAtEnd ("0").trimCharactersAtEnd (".");
    return shorter + text.substring (number.length());
}

/** A number and its unit, with the unit's prefix worked in: "1.2 kHz" is 1200 "hz". */
struct Quantity
{
    double number = 0;
    juce::String unit;
};

std::optional<Quantity> readQuantity (const juce::String& text)
{
    const auto trimmed = text.trim().toLowerCase().replace ("\xe2\x88\x9e", "inf");
    const auto digits = trimmed.trimCharactersAtStart ("+-");
    const bool isInfinite = digits.startsWith ("inf");
    if (! isInfinite && ! digits.startsWithChar ('.') && ! juce::CharacterFunctions::isDigit (digits[0])) return {};

    Quantity q;
    q.number = isInfinite ? std::numeric_limits<double>::infinity() * (trimmed.startsWithChar ('-') ? -1 : 1) : trimmed.getDoubleValue();
    q.unit = (isInfinite ? digits.substring (3) : digits.trimCharactersAtStart ("0123456789.")).trim();
    if (q.unit.containsAnyOf ("0123456789")) return {};      // "1/8" or "2 x 4" isn't a quantity

    if (q.unit == "khz" || q.unit == "k")   { q.number *= 1000; q.unit = "hz"; }
    else if (q.unit == "s" || q.unit == "sec" || q.unit == "seconds") { q.number *= 1000; q.unit = "ms"; }
    return q;
}

/** Close enough that the rest is the rounding of what the plugin displays. */
bool isSame (double a, double b)        { return a == b || std::abs (a - b) <= 0.011 * std::max ({ std::abs (a), std::abs (b), 0.1 }); }

/** Finds a number by halving, for plugins that can't turn text into a value themselves. */
std::optional<float> searchFor (juce::AudioProcessorParameter& p, const Quantity& wanted)
{
    const auto numberAt = [&] (float position) -> std::optional<double>
    {
        const auto q = readQuantity (textAt (p, position));
        if (! q || (wanted.unit.isNotEmpty() && q->unit.isNotEmpty() && q->unit != wanted.unit)) return {};
        return q->number;
    };

    constexpr int numPoints = 32;
    const auto first = numberAt (0), last = numberAt (1);
    if (! first || ! last) return {};
    const bool isRising = *last > *first;

    // Halving only works on a scale that moves one way.
    for (double previous = *first; int i : std::views::iota (1, numPoints + 1))
    {
        const auto next = numberAt ((float) i / numPoints);
        if (! next || (isRising ? *next < previous : *next > previous)) return {};
        previous = *next;
    }

    if (wanted.number < std::min (*first, *last) && ! isSame (wanted.number, std::min (*first, *last))) return {};
    if (wanted.number > std::max (*first, *last) && ! isSame (wanted.number, std::max (*first, *last))) return {};
    float low = 0, high = 1;

    for (int i = 0; i < 24; ++i)
    {
        const float middle = 0.5f * (low + high);
        const auto number = numberAt (middle);
        if (! number) return {};
        ((*number < wanted.number) == isRising ? low : high) = middle;
    }

    const auto distance = [&] (float position)
    {
        const auto n = numberAt (position);
        return ! n ? std::numeric_limits<double>::infinity() : *n == wanted.number ? 0.0 : std::abs (*n - wanted.number);       // both can be infinite
    };
    return distance (low) < distance (high) ? low : high;
}
}

juce::AudioProcessorParameter* parameterInPlugin (const te::ExternalPlugin& plugin, const te::AutomatableParameter& parameter)
{
    auto* instance = plugin.getAudioPluginInstance();
    if (instance == nullptr) return nullptr;
    auto& all = instance->getParameters();

    // Our patch to the engine gives parameters without a usable id "#" and their index.
    if (parameter.paramID.startsWithChar ('#')) return all[parameter.paramID.substring (1).getIntValue()];

    for (auto* p : all)
        if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (p); hosted != nullptr && hosted->getParameterID() == parameter.paramID)
            return p;

    return nullptr;
}

void takeValues (const te::ExternalPlugin& plugin)
{
    auto* instance = plugin.getAudioPluginInstance();
    if (instance == nullptr) return;
    std::unordered_map<juce::String, juce::AudioProcessorParameter*> byId;
    for (auto* p : instance->getParameters())
        if (auto* hosted = dynamic_cast<juce::HostedAudioProcessorParameter*> (p)) byId.try_emplace (hosted->getParameterID(), p);

    for (auto* parameter : plugin.getAutomatableParameters())
    {
        const auto known = byId.find (parameter->paramID);
        auto* p = known != byId.end() ? known->second : parameterInPlugin (plugin, *parameter);
        if (p != nullptr && ! parameter->hasActiveModifierAssignments()) parameter->setParameter (p->getValue(), juce::sendNotificationSync);
    }
}

/** The engine's own two for how much of the plugin is heard. Plugins have some with the same names. */
bool isEngines (const te::ExternalPlugin& plugin, const te::AutomatableParameter* p)      { return p == plugin.dryGain.get() || p == plugin.wetGain.get(); }

te::AutomatableParameter* findParameter (const te::ExternalPlugin& plugin, std::string_view name)
{
    const auto wanted = toString (name);

    for (const bool wantsEngines : { false, true })
        for (auto* p : plugin.getAutomatableParameters())
            if (isEngines (plugin, p) == wantsEngines && p->getParameterName().equalsIgnoreCase (wanted)) return p;

    return plugin.getAutomatableParameterByID (wanted).get();
}

std::vector<te::AutomatableParameter*> searchParameters (const te::ExternalPlugin& plugin, std::string_view text)
{
    const auto words = juce::StringArray::fromTokens (toString (text), " ", {});
    std::vector<te::AutomatableParameter*> result;

    for (auto* p : plugin.getAutomatableParameters())
    {
        const auto name = p->getParameterName();
        if (isEngines (plugin, p) && findParameter (plugin, name.toStdString()) != p) continue;
        if (std::all_of (words.begin(), words.end(), [&] (auto& w) { return name.containsIgnoreCase (w); })) result.push_back (p);
    }

    return result;
}

std::string displayedValue (const te::ExternalPlugin& plugin, const te::AutomatableParameter& parameter)
{
    return displayedValue (plugin, parameter, parameter.getCurrentExplicitValue());
}

std::string displayedValue (const te::ExternalPlugin& plugin, const te::AutomatableParameter& parameter, float position)
{
    if (auto* p = parameterInPlugin (plugin, parameter)) return shortened (textAt (*p, position)).toStdString();
    return const_cast<te::AutomatableParameter&> (parameter).valueToString (position).toStdString();
}

Result<float> positionFor (const te::ExternalPlugin& plugin, const te::AutomatableParameter& parameter, std::string_view given)
{
    const auto text = toString (given).trim();
    const auto name = parameter.getParameterName().toStdString();

    if (text.startsWithChar ('@'))
    {
        const auto position = text.substring (1).getDoubleValue();
        if (! text.substring (1).containsOnly ("0123456789.") || text.length() < 2 || position > 1) return Error { "a position goes from @0 to @1" };
        return (float) position;
    }

    auto* p = parameterInPlugin (plugin, parameter);
    if (p == nullptr) return Error { name + " only takes a position, from @0 to @1" };
    const auto wanted = readQuantity (text);

    const auto shows = [&] (float position)
    {
        const auto shown = textAt (*p, position);
        if (shown.equalsIgnoreCase (text) || p->getText (position, 128).trim().equalsIgnoreCase (text)) return true;
        const auto q = readQuantity (shown);
        return wanted && q && isSame (q->number, wanted->number) && (q->unit == wanted->unit || q->unit.isEmpty() || wanted->unit.isEmpty());
    };

    // What it shows already changes nothing, also for the few that show the same text everywhere.
    if (const float now = parameter.getCurrentExplicitValue(); shows (now) && displayedValue (plugin, parameter) == text.toStdString()) return now;

    // Named steps are compared one by one. VST3 plugins don't list them, but do show them.
    if (const int steps = p->getNumSteps(); p->isDiscrete() && steps > 1 && steps <= 1024)
        for (int i = 0; i < steps; ++i)
            if (const float position = (float) i / (float) (steps - 1); shows (position)) return position;

    // Many plugins misread text, so the answer only counts if they show it the same way.
    if (const float position = p->getValueForText (text); position >= 0 && position <= 1 && shows (position)) return position;

    // Some only show the value that they have, whatever they are asked, so there is nothing to compare with.
    if (const float position = p->getValueForText (text); position >= 0 && position <= 1 && textAt (*p, 0) == textAt (*p, 1)) return position;

    if (wanted)
        if (const auto position = searchFor (*p, *wanted); position && shows (*position)) return *position;

    return Error { name + " can't be set to '" + text.toStdString() + "'. It shows " + displayedValue (plugin, parameter) + ", and goes from "
                     + shortened (textAt (*p, 0)).toStdString() + " to " + shortened (textAt (*p, 1)).toStdString() + ". '@0.5' sets its position from 0 to 1" };
}
}
