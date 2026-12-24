#include "dsp/synth/Connections.h"
#include "dsp/core/Numbers.h"
#include <algorithm>
#include <cmath>

namespace daw::dsp::polysynth
{
namespace
{
/** "LFO 1" and "lfo1" are the same, and "env2" is short for "Envelope 2". */
std::string plain (std::string_view name)
{
    std::string text;
    for (const char c : lowerCase (name)) if (c != ' ' && c != '-') text += c;
    if (text.starts_with ("envelope")) text.erase (3, 5);
    return text;
}

std::string_view takeWord (std::string_view& text)
{
    text = trimmed (text);
    const auto word = text.substr (0, text.find (' '));
    text.remove_prefix (word.size());
    return word;
}

/** Reads "LFO 1 > filter1.cutoff 2oct via Macro 1 curve 30%". Returns what is wrong with it. */
std::string parseOne (const ParameterTable& table, std::string_view text, Connection& c)
{
    const auto arrow = text.find ('>');
    if (arrow == std::string_view::npos) return "write it as LFO 1 > filter1.cutoff 2oct";

    const auto unknownSource = [] (std::string_view name) { return "there is no source '" + std::string (trimmed (name)) + "'"; };
    const auto from = findSource (table, text.substr (0, arrow));
    if (! from) return unknownSource (text.substr (0, arrow));

    auto rest = text.substr (arrow + 1);
    const auto target = takeWord (rest), written = takeWord (rest);
    const auto to = findDestination (table, target);
    if (! to) return "nothing can move '" + std::string (target) + "'";

    const auto amount = parseAmount (table, *to, written);
    if (! amount.error.empty()) return amount.error;
    c = { *from, *to, source::none, amount.share, 0 };

    while (! trimmed (rest).empty())
    {
        const auto word = lowerCase (takeWord (rest));

        if (word == "via")
        {
            const auto name = rest.substr (0, std::min (rest.size(), lowerCase (rest).find (" curve ")));
            const auto via = findSource (table, name);
            if (! via) return unknownSource (name);
            c.via = *via;
            rest.remove_prefix (name.size());
        }
        else if (word == "curve")
        {
            auto number = takeWord (rest);
            const auto curve = takeNumber (number);
            if (! curve || (! number.empty() && number != "%") || std::abs (*curve) > 100) return "a curve goes from -100% to 100%";
            c.curve = (float) *curve;
        }
        else
            return "'" + word + "' is not expected there; after the amount only via and curve can follow";
    }

    return {};
}
}

std::optional<int> ConnectionList::freeSlot() const
{
    const auto free = std::find_if (slots.begin(), slots.end(), [] (auto& c) { return ! c.isUsed(); });
    return free != slots.end() ? std::optional ((int) (free - slots.begin())) : std::nullopt;
}

std::optional<int> findSource (const ParameterTable& table, std::string_view name)
{
    const auto wanted = plain (name);
    for (std::size_t i = 1; i < table.sourceNames.size(); ++i)
        if (plain (table.sourceNames[i]) == wanted) return (int) i;
    return {};
}

std::optional<int> findDestination (const ParameterTable& table, std::string_view id)
{
    const auto wanted = lowerCase (trimmed (id));
    for (std::size_t i = 1; i < table.destinations.size(); ++i)
        if (lowerCase (table.destinations[i].id) == wanted) return (int) i;
    return {};
}

double AmountScale::shareOf (double amount) const       { return isFactor() ? std::log2 (amount) / full : amount / full; }
double AmountScale::amountOf (double share) const       { return isFactor() ? std::exp2 (share * full) : share * full; }

AmountScale amountScale (const ParameterTable& table, int d)
{
    const int index = table.destinations[(std::size_t) d].parameter;
    if (index < 0) return { "st", (double) destination::pitchRange };

    const auto& info = table.info[(std::size_t) index];
    if (info.scale == Scale::logarithmic) return { info.unit == Unit::hertz ? "oct" : "x", std::log2 ((double) info.max / (double) info.min) };

    const double span = (double) info.max - (double) info.min;

    switch (info.unit)
    {
        case Unit::decibels:    return { "dB", span };
        case Unit::semitones:   return { "st", span };
        case Unit::cents:       return { "ct", span };
        case Unit::degrees:     return { "deg", span };
        case Unit::percent:     return { "%", span };
        default:                return { "", span };
    }
}

std::string printAmount (const ParameterTable& table, int d, float share)
{
    const auto scale = amountScale (table, d);
    const double amount = scale.amountOf ((double) share);
    const int decimals = std::abs (amount) < 1 ? 4 : std::abs (amount) < 10 ? 3 : 2;
    return scale.isFactor() ? "x" + printNumber (amount, decimals) : printNumber (amount, decimals) + std::string (scale.unit);
}

ParsedAmount parseAmount (const ParameterTable& table, int d, std::string_view text)
{
    const auto scale = amountScale (table, d);
    const std::string name (table.destinations[(std::size_t) d].id), example = scale.isFactor() ? "x2 or x.5" : (scale.full < 24 ? "2" : "12") + std::string (scale.unit);

    auto rest = trimmed (text);
    if (scale.isFactor() && ! rest.empty() && (rest.front() == 'x' || rest.front() == 'X')) rest.remove_prefix (1);
    else if (scale.isFactor()) rest = {};

    const auto value = takeNumber (rest);
    const bool hasUnit = scale.isFactor() ? rest.empty() : lowerCase (rest) == lowerCase (scale.unit);
    if (! value || ! hasUnit || (scale.isFactor() && *value <= 0)) return { 0, name + " needs an amount such as " + example };

    const double share = scale.shareOf (*value);
    if (std::abs (share) > 1.0001) return { 0, name + " moves by at most " + printAmount (table, d, 1) };
    return { (float) std::clamp (share, -1.0, 1.0), {} };
}

ParsedConnections parseConnections (const ParameterTable& table, std::string_view text)
{
    auto list = std::make_shared<ConnectionList>();
    if (trimmed (text).empty()) return { list };

    for (std::size_t i = 0;; ++i)
    {
        const auto comma = text.find (',');
        const auto one = trimmed (text.substr (0, comma));

        if (! one.empty())
        {
            if (i >= list->slots.size()) return { nullptr, "there is room for " + std::to_string (numModSlots) + " connections" };
            if (const auto error = parseOne (table, one, list->slots[i]); ! error.empty()) return { nullptr, "'" + std::string (one) + "': " + error };
        }

        if (comma == std::string_view::npos) break;
        text.remove_prefix (comma + 1);
    }

    return { list };
}

std::string printConnections (const ParameterTable& table, const ConnectionList& list)
{
    std::string text;
    std::size_t numCommas = 0;

    for (std::size_t i = 0; i < list.slots.size(); ++i)
    {
        const auto& c = list.slots[i];
        if (! c.isUsed()) continue;

        for (; numCommas < i; ++numCommas) text += ",";
        if (! text.empty()) text += " ";

        text += std::string (table.sourceNames[(std::size_t) c.source]) + " > " + std::string (table.destinations[(std::size_t) c.destination].id)
                 + " " + printAmount (table, c.destination, c.amount);
        if (c.via != source::none) text += " via " + std::string (table.sourceNames[(std::size_t) c.via]);
        if (c.curve != 0) text += " curve " + printNumber (c.curve, 1) + "%";
    }

    return text;
}
}
