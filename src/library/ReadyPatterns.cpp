#include "ReadyPatterns.h"
#include "ReadyPatternFiles.h"
#include <algorithm>
#include <array>

namespace daw::library
{
namespace
{
constexpr std::array<std::string_view, 4> kinds { "drums", "bass", "chords", "melody" };
constexpr std::array<std::string_view, 4> roles { "basic", "variation", "fill", "" };

juce::String toJuce (std::string_view text)     { return juce::String::fromUTF8 (text.data(), (int) text.size()); }

/** In lower case, and without the hyphens and signs that people write or leave out. */
juce::StringArray wordsIn (std::string_view text)
{
    auto words = juce::StringArray::fromTokens (toJuce (text).toLowerCase().removeCharacters ("-&"), " ,'\"", {});
    words.removeEmptyStrings();
    return words;
}

std::vector<ReadyPattern> readAll()
{
    std::vector<ReadyPattern> list;

    for (int i = 0; i < ReadyPatternFiles::namedResourceListSize; ++i)
    {
        int size = 0;
        const auto* data = ReadyPatternFiles::getNamedResource (ReadyPatternFiles::namedResourceList[i], size);
        const auto name = juce::String::fromUTF8 (ReadyPatternFiles::originalFilenames[i]).upToLastOccurrenceOf (".pattern", false, false);
        auto pattern = parseReadyPattern (name.toStdString(), juce::String::fromUTF8 (data, size));
        jassert (pattern);
        list.push_back (std::move (*pattern));
    }

    const auto rank = [] (const ReadyPattern& p) { return std::tuple (std::ranges::find (kinds, p.kind) - kinds.begin(), p.style, std::ranges::find (roles, p.role) - roles.begin()); };
    std::ranges::sort (list, [&] (auto& a, auto& b) { return rank (a) < rank (b); });
    return list;
}
}

Result<ReadyPattern> parseReadyPattern (std::string name, const juce::String& text)
{
    ReadyPattern p;
    p.name = std::move (name);
    const auto lines = juce::StringArray::fromLines (text);
    int at = 0;

    for (; at < lines.size() && lines[at].trim().isNotEmpty(); ++at)
    {
        const auto key = lines[at].upToFirstOccurrenceOf ("=", false, false).trim();
        const auto value = lines[at].fromFirstOccurrenceOf ("=", false, false).trim();
        auto* const field = key == "kind" ? &p.kind : key == "role" ? &p.role : key == "style" ? &p.style : key == "sound" ? &p.sound : key == "key" ? &p.key : key == "chords" ? &p.chords : nullptr;

        if (field != nullptr)       *field = value.toStdString();
        else if (key == "meter")
        {
            const auto meter = notation::parseMeter (value.toStdString());
            if (! meter) return meter.error();
            p.meter = *meter;
        }
        else if (key == "tempo")    p.tempo = value.getDoubleValue();
        else if (key == "swing")    p.swing = value.getIntValue();
        else                        return Error { "'" + lines[at].toStdString() + "' says nothing that a pattern has" };
    }

    p.notes = lines.joinIntoString ("\n", at).trim().toStdString();
    if (std::ranges::find (kinds, p.kind) == kinds.end()) return Error { "its kind has to be drums, bass, chords or melody" };
    if (p.notes.empty()) return Error { "it has no notes" };
    return p;
}

const std::vector<ReadyPattern>& readyPatterns()
{
    static const auto list = readAll();
    return list;
}

std::vector<const ReadyPattern*> findReadyPatterns (std::string_view query, std::string_view kind)
{
    const auto wanted = wordsIn (query);
    std::vector<const ReadyPattern*> found;

    for (auto& p : readyPatterns())
    {
        const auto known = wordsIn (p.name + " " + p.kind + " " + p.role + " " + p.style + " " + p.meter.toString());
        const auto isKnown = [&] (const juce::String& word) { return std::any_of (known.begin(), known.end(), [&] (auto& k) { return k.startsWith (word); }); };
        if ((kind.empty() || p.kind == kind) && std::all_of (wanted.begin(), wanted.end(), isKnown)) found.push_back (&p);
    }

    return found;
}

Result<const ReadyPattern*> readyPattern (std::string_view name)
{
    for (auto& p : readyPatterns()) if (toJuce (p.name).equalsIgnoreCase (toJuce (name))) return &p;

    const auto close = findReadyPatterns (name);
    if (close.size() == 1) return close.front();
    std::string names;
    for (std::size_t i = 0; i < std::min<std::size_t> (close.size(), 6); ++i) names += (i == 0 ? "" : ", ") + close[i]->name;
    return Error { "there is no ready pattern '" + std::string (name) + "'" + (names.empty() ? "" : "; close to it: " + names) + ". read(\"ready('trap', kind=drums)\") lists them" };
}
}
