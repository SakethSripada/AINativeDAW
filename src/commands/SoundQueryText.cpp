#include "SoundQueryText.h"
#include "base/Text.h"

namespace daw::commands
{
namespace
{
constexpr std::size_t longestList = 30;

juce::String toJuce (const std::string& text)       { return juce::String (juce::CharPointer_UTF8 (text.c_str())); }

Result<juce::Range<double>> readTempo (const juce::String& text)
{
    const auto from = text.upToFirstOccurrenceOf ("..", false, false).trim(), to = text.contains ("..") ? text.fromFirstOccurrenceOf ("..", false, false).trim() : from;
    if (from.isEmpty() || to.isEmpty() || ! from.containsOnly ("0123456789.") || ! to.containsOnly ("0123456789.") || from.getDoubleValue() > to.getDoubleValue())
        return Error { "'" + text.toStdString() + "' is not a tempo; write tempo=142 or tempo=80..100" };

    // Files that were measured rather than named are a little off.
    return juce::Range<double> (from.getDoubleValue() - 0.5, to.getDoubleValue() + 0.5);
}

Status readType (const juce::String& text, library::SoundQuery& q)
{
    const auto type = text.toLowerCase().toStdString();
    std::string all = "loop, one shot";
    for (auto& t : library::soundTypes()) all += std::string (", ") + t.id;
    q.type = type;
    for (auto& t : library::soundTypes()) if (type == t.id) return Ok {};
    if (type == "loop" || type == "one shot") return Ok {};
    return Error { "'" + type + "' is not a type of sound; there are " + all };
}

Result<library::SoundQuery> readQuery (const std::string& text)
{
    library::SoundQuery q;

    for (auto part : juce::StringArray::fromTokens (toJuce (text), ",", "\"'"))
    {
        part = part.trim();
        const bool isQuoted = part.startsWithChar ('\'') || part.startsWithChar ('"');
        const auto name = isQuoted || ! part.containsChar ('=') ? juce::String() : part.upToFirstOccurrenceOf ("=", false, false).trim();
        const auto value = (name.isEmpty() ? part : part.fromFirstOccurrenceOf ("=", false, false)).trim().unquoted().trim();

        if (name.isEmpty())
        {
            q.words << " " << value;
        }
        else if (name == "type")
        {
            if (auto status = readType (value, q); ! status) return status.error();
        }
        else if (name == "tempo")
        {
            const auto tempo = readTempo (value);
            if (! tempo) return tempo.error();
            q.tempo = *tempo;
        }
        else if (name == "key")
        {
            q.key = MusicalKey::parse (value);
            if (! q.key) return Error { "'" + value.toStdString() + "' is not a key; write key=Fm or key=Ab" };
        }
        else
        {
            return Error { "the library can't be searched by " + name.toStdString() + "; use words, type, tempo and key, as in library('dusty', type=kick)" };
        }
    }

    return q;
}

std::string soundLine (const library::Sound& s)
{
    auto text = quoteText (s.path.toStdString());
    if (! s.facts.type.empty()) text += " " + s.facts.type;
    if (s.facts.isLoop) text += " loop";
    if (s.facts.tempo) text += " " + juce::String (juce::roundToInt (*s.facts.tempo * 10) / 10.0).toStdString() + "bpm";
    if (s.facts.key) text += " " + s.facts.key->toText().toStdString();
    if (s.seconds > 0) text += " " + juce::String (s.seconds, s.seconds < 10 ? 2 : 0).toStdString() + "s";
    return text;
}
}

Result<std::string> listSounds (const library::SoundLibrary& sounds, const std::string& query, const std::function<bool (const juce::File&)>& mayUse)
{
    auto q = readQuery (query);
    if (! q) return q.error();

    // Searched as if the other folders weren't there, so that nothing in the answer comes from them.
    const auto all = sounds.index();
    for (auto& folder : all->folders) q->folders.push_back (! mayUse || mayUse (folder));
    if (std::none_of (q->folders.begin(), q->folders.end(), [] (bool b) { return b; }))
        return Error { ! mayUse ? "the user hasn't added any folders of sounds" : "the user hasn't let agents use any folder of sounds; they can in the browser" };

    const auto found = library::search (*all, *q);
    std::string text;
    if (found.instead.isNotEmpty()) text = "nothing has these words; found " + quoteText (found.instead.toStdString()) + " instead";
    std::size_t listed = 0;

    for (auto* s : found.sounds)
    {
        // A link may lead out of the folder, which only the file itself can tell.
        if (mayUse && ! mayUse (s->file())) continue;
        if (++listed > longestList) { text += "\n... and more; use more words, type, tempo or key"; break; }
        text += (text.empty() ? "" : "\n") + soundLine (*s);
    }

    if (listed == 0) text = "no sound fits";
    if (! all->isComplete) text += "\nthe folders are still being read, so there may be more later";
    return text;
}
}
