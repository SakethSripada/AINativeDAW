#include "Notes.h"
#include "Pitch.h"
#include "base/Text.h"
#include <algorithm>
#include <cctype>

namespace daw::notation
{
namespace
{
// A few characters can ask for millions of notes: "1..4.99/.001 | %*999".
constexpr std::size_t maxNotes = 100000;
constexpr const char* tooMany = "that makes more than 100000 notes";

std::string quoted (std::string_view s)     { return "'" + std::string (s) + "'"; }
bool isSpace (char c)                       { return c == ' ' || c == '\t' || c == '\r'; }

std::string_view trimmed (std::string_view s)
{
    while (! s.empty() && isSpace (s.front())) s.remove_prefix (1);
    while (! s.empty() && isSpace (s.back()))  s.remove_suffix (1);
    return s;
}

bool equalIgnoringCase (std::string_view a, std::string_view b)
{
    return std::equal (a.begin(), a.end(), b.begin(), b.end(),
                       [] (unsigned char x, unsigned char y) { return std::tolower (x) == std::tolower (y); });
}

/** Splits at any of the separators, except inside brackets and quotes. */
std::vector<std::string_view> split (std::string_view text, std::string_view separators, bool keepEmpty)
{
    std::vector<std::string_view> parts;
    std::size_t start = 0;
    int depth = 0;
    bool inQuotes = false;

    for (std::size_t i = 0; i <= text.size(); ++i)
    {
        if (i < text.size())
        {
            const char c = text[i];
            if (c == '"') inQuotes = ! inQuotes;
            else if (c == '[' || c == '{' || c == '(') ++depth;
            else if (c == ']' || c == '}' || c == ')') --depth;
            if (inQuotes || depth > 0 || separators.find (c) == std::string_view::npos) continue;
        }

        if (keepEmpty || i > start)
            parts.push_back (text.substr (start, i - start));

        start = i + 1;
    }

    return parts;
}

struct LineDefaults
{
    int channel = 0, pitch = -1, velocity = 100;
    Ticks length = ticksPerBeat / 4;
};

struct Modifiers
{
    Note note;
    int endVelocity = -1, count = 1;
};

/** Reads the letters after an event's time: v90, v60-110, !, %50, m, p-20, f5, u64, *6. */
Result<Modifiers> parseModifiers (std::string_view text, int velocity)
{
    Modifiers m;
    m.note.velocity = velocity;

    const auto number = [&] (int low, int high, const char* name) -> Result<int>
    {
        std::size_t used = 0;
        int value = 0, sign = 1;

        if (! text.empty() && text[0] == '-' && low < 0) { sign = -1; ++used; }
        const auto firstDigit = used;

        while (used < text.size() && std::isdigit ((unsigned char) text[used]) && used < firstDigit + 5)
            value = value * 10 + (text[used++] - '0');

        if (used == firstDigit)
            return Error { std::string (name) + " needs a number" };

        text.remove_prefix (used);
        value *= sign;

        if (value < low || value > high)
            return Error { std::string (name) + " " + std::to_string (value) + " is outside " + std::to_string (low) + ".." + std::to_string (high) };

        return value;
    };

    while (! text.empty())
    {
        const char kind = text.front();
        text.remove_prefix (1);

        if (kind == '!') { m.note.velocity = 120; continue; }
        if (kind == 'm') { m.note.mute = true; continue; }

        const auto assign = [&] (int& target, int low, int high, const char* name) -> Status
        {
            const auto value = number (low, high, name);
            if (! value) return value.error();
            target = *value;
            return Ok {};
        };

        Status status = Ok {};

        switch (kind)
        {
            case 'v':
                status = assign (m.note.velocity, 1, 127, "velocity");

                if (status && ! text.empty() && text[0] == '-')
                {
                    text.remove_prefix (1);
                    status = assign (m.endVelocity, 1, 127, "velocity");
                }
                break;

            case '%': status = assign (m.note.chance, 1, 100, "chance"); break;
            case 'p': status = assign (m.note.pan, -100, 100, "pan"); break;
            case 'f': status = assign (m.note.fine, -100, 100, "fine pitch"); break;
            case 'u': status = assign (m.note.release, 0, 127, "release velocity"); break;
            case '*': status = assign (m.count, 1, 64, "roll count"); break;
            default:  return Error { "expected [pitch@]beat[:length][modifiers], e.g. C4@2.5:1v90" };
        }

        if (! status) return status.error();
    }

    return m;
}

Result<std::vector<int>> parsePitches (std::string_view text)
{
    if (text.size() >= 2 && text.front() == '{' && text.back() == '}')
        return parseChord (text.substr (1, text.size() - 2));

    std::vector<int> pitches;
    const bool isList = text.size() >= 2 && text.front() == '[' && text.back() == ']';

    for (auto part : split (isList ? text.substr (1, text.size() - 2) : text, " ,", false))
    {
        const auto pitch = parsePitch (part);
        if (! pitch) return pitch.error();
        pitches.push_back (*pitch);
    }

    if (pitches.empty()) return Error { "the chord is empty" };
    return pitches;
}

/** Where the time ends and the modifiers begin. */
std::size_t timeLength (std::string_view text)
{
    std::size_t n = 0;
    const auto digitAt = [&] (std::size_t i) { return i < text.size() && std::isdigit ((unsigned char) text[i]); };

    while (n < text.size())
    {
        const char c = text[n];
        const bool partOfTime = digitAt (n) || c == '/' || (c == '.' && digitAt (n + 1))
                                 || ((c == '+' || c == '-') && digitAt (n + 1)) || (c == 't' && n > 0);
        if (! partOfTime) break;
        ++n;
    }

    return n;
}

Result<std::vector<Note>> parseEvent (std::string_view text, const LineDefaults& defaults, Ticks ticksPerBar)
{
    const Error malformed { "expected [pitch@]beat[:length][modifiers], e.g. C4@2.5:1v90" };
    bool slide = false;

    if (text.front() == '>')
    {
        slide = true;
        text.remove_prefix (1);
    }

    std::vector<int> pitches;

    if (const auto at = text.find ('@'); at != std::string_view::npos)
    {
        auto parsed = parsePitches (text.substr (0, at));

        if (! parsed)
        {
            const auto beat = text.substr (0, at), pitch = text.substr (at + 1);
            if (parsePitches (pitch)) return Error { "the pitch goes first; write " + std::string (pitch) + "@" + std::string (beat) };
            return parsed.error();
        }

        pitches = std::move (*parsed);
        text.remove_prefix (at + 1);
    }
    else if (defaults.pitch >= 0)
    {
        pitches = { defaults.pitch };
    }
    else
    {
        return Error { "no pitch; write C4@" + std::string (text) + " or start the line with 'C4: '" };
    }

    const auto takeTime = [&]() -> std::optional<Ticks>
    {
        const auto n = timeLength (text);
        const auto time = parseTicks (text.substr (0, n));
        text.remove_prefix (n);
        return time;
    };

    const auto first = takeTime();
    if (! first) return malformed;
    Ticks last = *first, step = 1;

    if (text.starts_with (".."))
    {
        text.remove_prefix (2);

        // The step follows a slash, which could also belong to a fraction: "1..4/.5", "1..2+1/3/1/3".
        const auto n = timeLength (text);
        const auto range = text.substr (0, n);
        const auto plus = range.find ('+');
        const auto slash = range.find ('/', plus == std::string_view::npos ? 0 : range.find ('/') + 1);
        if (slash == std::string_view::npos) return Error { "a range needs a step: 1..4.5/.5" };
        const auto end = parseTicks (range.substr (0, slash)), every = parseTicks (range.substr (slash + 1));
        if (! end || ! every || *every <= 0) return Error { "a range is written first..last/step, e.g. 1..4.5/.5" };
        last = *end;
        step = *every;
        text.remove_prefix (n);
    }

    Ticks length = defaults.length;

    if (! text.empty() && text.front() == ':')
    {
        text.remove_prefix (1);
        const auto value = takeTime();
        if (! value || *value <= 0) return malformed;
        length = *value;
    }

    const auto modifiers = parseModifiers (text, defaults.velocity);
    if (! modifiers) return modifiers.error();

    std::vector<Note> notes;

    for (Ticks onset = *first - ticksPerBeat; onset <= last - ticksPerBeat; onset += step)
    {
        if (onset < -ticksPerBeat || onset >= ticksPerBar)
            return Error { "beat " + printTicks (onset + ticksPerBeat) + " is outside this bar, which has beats 1 to "
                             + printTicks (ticksPerBar) + "; put later notes after the next |" };

        const int count = modifiers->count;

        for (int i = 0; i < count; ++i)
        {
            Note note = modifiers->note;
            note.slide = slide;
            const auto from = scaled (length, i, count), to = scaled (length, i + 1, count);
            note.start = onset + from;
            note.length = std::max<Ticks> (1, to - from);

            if (modifiers->endVelocity > 0 && count > 1)
                note.velocity = (int) scaled (note.velocity * (count - 1 - i) + modifiers->endVelocity * i, 1, count - 1);

            for (int pitch : pitches)
            {
                if (notes.size() >= maxNotes) return Error { tooMany };
                note.pitch = pitch;
                notes.push_back (note);
            }
        }
    }

    if (notes.empty())
        return Error { "the range ends before it starts" };

    return notes;
}

/** Finds the lane name, if the line has one, and leaves the rest of the line in text. */
Result<LineDefaults> takeHeader (std::string_view& text, const NotesContext& context, ChannelNotes& result)
{
    LineDefaults defaults;
    defaults.channel = context.defaultChannel;
    defaults.pitch = context.defaultPitch;

    // A header ends with a colon and a space; a colon inside an event is followed by a length.
    std::size_t colon = std::string_view::npos;
    bool inQuotes = false;

    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const char c = text[i];
        if (c == '"') inQuotes = ! inQuotes;
        if (inQuotes) continue;
        if (c == '@' || c == '|' || c == '[' || c == '{') break;
        if (c == ':' && (i + 1 == text.size() || isSpace (text[i + 1]))) { colon = i; break; }
    }

    if (colon == std::string_view::npos)
        return defaults;

    auto header = trimmed (text.substr (0, colon));
    text.remove_prefix (colon + 1);
    std::string_view settings;

    if (const auto open = header.find ('('); open != std::string_view::npos && header.back() == ')' && header.front() != '"')
    {
        settings = header.substr (open + 1, header.size() - open - 2);
        header = trimmed (header.substr (0, open));
    }
    else if (header.size() > 1 && header.front() == '"')
    {
        const auto close = header.find ('"', 1);
        const auto after = trimmed (header.substr (std::min (close + 1, header.size())));
        if (after.size() > 1 && after.front() == '(' && after.back() == ')')
            settings = after.substr (1, after.size() - 2);
        header = header.substr (1, close - 1);
    }

    const auto lane = std::find_if (context.lanes.begin(), context.lanes.end(),
                                    [&] (const Lane& l) { return equalIgnoringCase (l.name, header); });

    if (lane != context.lanes.end())
    {
        defaults.channel = lane->channel;
        defaults.pitch = lane->pitch;
    }
    else if (const auto pitch = parsePitch (header))
    {
        defaults.pitch = *pitch;
    }
    else
    {
        std::string known;
        for (auto& l : context.lanes)
            known += (known.empty() ? "" : ", ") + quoteUnlessWord (l.name);
        return Error { "no lane called " + quoted (header) + (known.empty() ? "" : "; lanes here: " + known) };
    }

    for (auto word : split (settings, " ,", false))
    {
        if (word.front() == 'v')
        {
            const auto parsed = parseModifiers (word, 100);
            if (! parsed) return parsed.error();
            defaults.velocity = parsed->note.velocity;
        }
        else if (const auto length = parseTicks (word); length && *length > 0)
        {
            defaults.length = *length;
        }
        else
        {
            return Error { quoted (word) + " in the lane's defaults is neither a length nor a velocity such as v90" };
        }
    }

    return defaults;
}

/** "%" or "%*3". Returns the number of repeats, or 0 if the token is something else. */
int repeatCount (std::string_view token)
{
    if (token == "%") return 1;
    if (! token.starts_with ("%*")) return 0;
    const auto count = parseTicks (token.substr (2));
    return count && *count % ticksPerBeat == 0 ? (int) std::clamp<Ticks> (*count / ticksPerBeat, 0, 999) : 0;
}

/** "b9" jumps to bar 9. */
int barJump (std::string_view token)
{
    if (token.size() < 2 || token[0] != 'b' || ! std::all_of (token.begin() + 1, token.end(), [] (unsigned char c) { return std::isdigit (c); }))
        return 0;

    return std::stoi (std::string (token.substr (1, 5)));
}
}

Result<ChannelNotes> parseNotes (std::string_view text, const NotesContext& context)
{
    // Models often write a line break as "\\n". A backslash means nothing else here.
    std::string unescaped (text);
    for (auto at = unescaped.find ("\\n"); at != std::string::npos; at = unescaped.find ("\\n", at)) unescaped.replace (at, 2, "\n");
    text = unescaped;

    ChannelNotes result;
    int lineNumber = 0;
    std::size_t noteCount = 0;

    for (auto line : split (text, "\n;", true))
    {
        ++lineNumber;
        line = trimmed (line);
        if (line.empty()) continue;

        const auto where = [&, lineNumber] { return lineNumber > 1 ? "notes line " + std::to_string (lineNumber) + ", " : std::string(); };
        const auto defaults = takeHeader (line, context, result);
        if (! defaults) return Error { where() + defaults.error().message };

        line = trimmed (line);
        if (line.starts_with ("|")) line.remove_prefix (1);
        if (line.ends_with ("|"))   line.remove_suffix (1);

        result[defaults->channel];
        std::map<int, std::vector<Note>> bars;      // starts are relative to the bar
        int bar = 0;

        for (auto segment : split (line, "|", true))
        {
            for (auto token : split (segment, " \t\r", false))
            {
                const auto fail = [&] (const std::string& message)
                {
                    return Error { where() + "bar " + std::to_string (bar + 1) + " " + quoted (token) + ": " + message };
                };

                if (const int target = barJump (token); target > 0)
                {
                    bar = target - 1;
                }
                else if (const int repeats = repeatCount (token); repeats > 0)
                {
                    const auto previous = bars.find (bar - 1);
                    if (previous == bars.end()) return fail ("there is no previous bar to repeat");
                    const auto source = previous->second;
                    noteCount += source.size() * (std::size_t) repeats;
                    if (noteCount > maxNotes) return fail (tooMany);

                    for (int i = 0; i < repeats; ++i)
                        bars[bar + i] = source;

                    bar += repeats - 1;
                }
                else if (token != "-")
                {
                    const auto notes = parseEvent (token, *defaults, context.ticksPerBar);
                    if (! notes) return fail (notes.error().message);
                    noteCount += notes->size();
                    if (noteCount > maxNotes) return fail (tooMany);
                    bars[bar].insert (bars[bar].end(), notes->begin(), notes->end());
                }
            }

            bars[bar];
            ++bar;
        }

        for (auto& [index, notes] : bars)
            for (auto note : notes)
            {
                note.start += index * context.ticksPerBar;

                if (note.start < 0)
                    return Error { where() + "a note starts before the pattern does" };

                result[defaults->channel].push_back (note);
            }
    }

    for (auto& [channel, notes] : result)
        std::sort (notes.begin(), notes.end());

    return result;
}

int countBars (std::string_view text)
{
    int most = 0;

    for (auto line : split (text, "\n;", true))
    {
        line = trimmed (line);
        if (line.empty()) continue;
        if (line.ends_with ("|")) line.remove_suffix (1);
        int bar = 0;

        for (auto segment : split (line, "|", true))
        {
            for (auto token : split (segment, " \t\r", false))
            {
                if (const int target = barJump (token); target > 0)         bar = target - 1;
                else if (const int repeats = repeatCount (token); repeats > 0) bar += repeats - 1;
            }

            ++bar;
        }

        most = std::max (most, bar);
    }

    return most;
}
}
