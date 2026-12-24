#include "Notes.h"
#include "Pitch.h"
#include "base/Text.h"
#include <algorithm>
#include <cctype>
#include <iterator>

namespace daw::notation
{
namespace
{
/** Consecutive equal hits written as one event. */
struct Roll
{
    Note first;
    Ticks span = 0;
    int count = 1, endVelocity = 0;

    bool operator== (const Roll&) const = default;
};

template <class T, class GetValue>
T mostCommon (const std::vector<Note>& notes, GetValue getValue)
{
    std::map<T, int> counts;
    for (auto& n : notes) ++counts[getValue (n)];
    return std::max_element (counts.rbegin(), counts.rend(), [] (auto& a, auto& b) { return a.second < b.second; })->first;
}

bool differOnlyInTimeAndVelocity (Note a, const Note& b)
{
    a.start = b.start;
    a.length = b.length;
    a.velocity = b.velocity;
    return a == b;
}

bool isRoll (std::span<const Note> notes)
{
    const auto count = (Ticks) notes.size();
    const auto& first = notes.front();
    const auto span = notes.back().start + notes.back().length - first.start;

    for (Ticks i = 0; i < count; ++i)
    {
        const auto& n = notes[(std::size_t) i];
        const auto from = scaled (span, i, count), to = scaled (span, i + 1, count);
        const auto velocity = scaled (first.velocity * (count - 1 - i) + notes.back().velocity * i, 1, count - 1);

        if (! differOnlyInTimeAndVelocity (first, n) || n.start != first.start + from || n.length != to - from || n.velocity != velocity)
            return false;
    }

    return true;
}

std::vector<Roll> findRolls (std::span<const Note> notes)
{
    std::vector<Roll> result;

    while (! notes.empty())
    {
        // Rolls are made of touching notes, so only that far ahead is worth testing.
        std::size_t touching = 1;
        while (touching < notes.size() && touching < 64
                && notes[touching].start == notes[touching - 1].start + notes[touching - 1].length)
            ++touching;

        std::size_t count = touching;
        while (count > 2 && ! isRoll (notes.first (count))) --count;
        if (count <= 2) count = 1;

        const auto& last = notes[count - 1];
        result.push_back ({ notes[0], last.start + last.length - notes[0].start, (int) count, last.velocity });
        notes = notes.subspan (count);
    }

    return result;
}

class LinePrinter
{
public:
    LinePrinter (Ticks length, int velocity, Ticks barLength)
        : defaultLength (length), defaultVelocity (velocity), ticksPerBar (barLength) {}

    std::string hits (const std::vector<Note>& bar) const
    {
        const auto rolls = findRolls (bar);
        std::string text;

        for (std::size_t i = 0; i < rolls.size();)
        {
            const auto& roll = rolls[i];
            std::size_t end = i + 1;
            const Ticks step = end < rolls.size() ? rolls[end].first.start - roll.first.start : 0;

            const auto continues = [&] (const Roll& next, const Roll& previous)
            {
                auto shifted = next;
                shifted.first.start = roll.first.start;
                return shifted == roll && next.first.start - previous.first.start == step;
            };

            if (step > 0 && roll.count == 1)
                while (end < rolls.size() && continues (rolls[end], rolls[end - 1]))
                    ++end;

            if (end - i < 3) end = i + 1;

            text += (text.empty() ? "" : " ") + slide (roll.first) + beat (roll.first);
            if (end - i >= 3) text += ".." + beat (rolls[end - 1].first) + "/" + printTicks (step);
            text += length (roll.span) + modifiers (roll.first, roll.endVelocity, roll.count);
            i = end;
        }

        return text.empty() ? "-" : text;
    }

    std::string chords (const std::vector<Note>& bar) const
    {
        std::string text;
        std::vector<bool> used (bar.size());

        for (std::size_t i = 0; i < bar.size(); ++i)
        {
            if (used[i]) continue;
            std::string pitches = printPitch (bar[i].pitch);
            bool isChord = false;

            for (std::size_t j = i + 1; j < bar.size() && bar[j].start == bar[i].start; ++j)
            {
                auto same = bar[j];
                same.pitch = bar[i].pitch;
                if (used[j] || same != bar[i]) continue;
                used[j] = isChord = true;
                pitches += " " + printPitch (bar[j].pitch);
            }

            text += (text.empty() ? "" : " ") + slide (bar[i]) + (isChord ? "[" + pitches + "]" : pitches) + "@" + beat (bar[i])
                      + length (bar[i].length) + modifiers (bar[i], bar[i].velocity, 1);
        }

        return text.empty() ? "-" : text;
    }

private:
    static std::string slide (const Note& n)        { return n.slide ? ">" : ""; }
    std::string beat (const Note& n) const          { return printTicks (n.start % ticksPerBar + ticksPerBeat); }
    std::string length (Ticks t) const              { return t == defaultLength ? "" : ":" + printTicks (t); }

    std::string modifiers (const Note& n, int endVelocity, int count) const
    {
        std::string text;
        const auto number = [&] (const char* name, int value) { text += name + std::to_string (value); };
        const bool ramps = count > 1 && endVelocity != n.velocity;

        if (n.velocity != defaultVelocity || ramps) number ("v", n.velocity);
        if (ramps)              number ("-", endVelocity);
        if (n.chance != 100)    number ("%", n.chance);
        if (n.mute)             text += "m";
        if (n.pan != 0)         number ("p", n.pan);
        if (n.fine != 0)        number ("f", n.fine);
        if (n.release != 64)    number ("u", n.release);
        if (count > 1)          number ("*", count);
        return text;
    }

    Ticks defaultLength;
    int defaultVelocity;
    Ticks ticksPerBar;
};

std::string joinBars (const std::vector<std::string>& bars)
{
    std::string text;
    auto end = bars.size();
    while (end > 1 && bars[end - 1] == "-") --end;

    for (std::size_t i = 0; i < end;)
    {
        std::size_t next = i + 1;
        while (next < end && bars[next] == bars[i]) ++next;
        text += (i > 0 ? " | " : "") + bars[i];

        if (bars[i] == "-")             for (auto n = i + 1; n < next; ++n) text += " | -";
        else if (next - i == 2)         text += " | %";
        else if (next - i > 2)          text += " | %*" + std::to_string (next - i - 1);

        i = next;
    }

    return text;
}

std::string headerName (const std::string& name)
{
    const bool plain = ! name.empty() && std::all_of (name.begin(), name.end(), [] (unsigned char c) { return std::isalnum (c) || c == '_'; });
    return plain ? name : quoteText (name);
}

/** The defaults of a lane that aren't the usual ones, as they stand behind its name. */
std::string settings (Ticks length, int velocity)
{
    std::string text;
    if (length != ticksPerBeat / 4) text += printTicks (length);
    if (velocity != 100)            text += (text.empty() ? "v" : " v") + std::to_string (velocity);
    return text.empty() ? "" : "(" + text + ")";
}

std::vector<std::vector<Note>> splitIntoBars (const std::vector<Note>& notes, Ticks ticksPerBar)
{
    std::vector<std::vector<Note>> bars (notes.empty() ? 1 : (std::size_t) (notes.back().start / ticksPerBar) + 1);
    for (auto& n : notes) bars[(std::size_t) (n.start / ticksPerBar)].push_back (n);
    return bars;
}
}

std::string printNotes (const ChannelNotes& channels, const NotesContext& context)
{
    std::vector<std::string> lines;

    for (auto [channel, notes] : channels)
    {
        std::sort (notes.begin(), notes.end());

        // Notes at a lane's own pitch read best as plain hits.
        for (auto& lane : context.lanes)
        {
            if (lane.channel != channel) continue;
            std::vector<Note> own;
            std::copy_if (notes.begin(), notes.end(), std::back_inserter (own), [&] (const Note& n) { return n.pitch == lane.pitch; });
            const auto laneCount = std::count_if (context.lanes.begin(), context.lanes.end(), [&, c = channel] (const Lane& l) { return l.channel == c; });
            const bool onlyLane = laneCount == 1;

            if (own.empty() && ! (onlyLane && notes.empty())) continue;
            if (onlyLane && own.size() != notes.size()) continue;       // a melody

            const auto length = own.empty() ? ticksPerBeat / 4 : mostCommon<Ticks> (own, [] (const Note& n) { return n.length; });
            const auto velocity = own.empty() ? 100 : mostCommon<int> (own, [] (const Note& n) { return n.velocity; });
            const LinePrinter printer (length, velocity, context.ticksPerBar);
            std::vector<std::string> bars;
            for (auto& bar : splitIntoBars (own, context.ticksPerBar)) bars.push_back (printer.hits (bar));
            lines.push_back (headerName (lane.name) + settings (length, velocity) + ": " + joinBars (bars));
            std::erase_if (notes, [&] (const Note& n) { return n.pitch == lane.pitch; });
        }

        if (notes.empty()) continue;

        const auto melody = [&, &played = notes] (Ticks length, int velocity)
        {
            const LinePrinter printer (length, velocity, context.ticksPerBar);
            std::vector<std::string> bars;
            for (auto& bar : splitIntoBars (played, context.ticksPerBar)) bars.push_back (printer.chords (bar));
            return joinBars (bars);
        };

        const auto lane = std::find_if (context.lanes.begin(), context.lanes.end(), [&, c = channel] (const Lane& l) { return l.channel == c; });
        const bool hasLane = lane != context.lanes.end();
        auto line = (hasLane && channel != context.defaultChannel ? headerName (lane->name) + ": " : "") + melody (ticksPerBeat / 4, 100);

        // What most notes share is said once, in front, where that is shorter.
        if (hasLane)
        {
            const auto length = mostCommon<Ticks> (notes, [] (const Note& n) { return n.length; });
            const auto velocity = mostCommon<int> (notes, [] (const Note& n) { return n.velocity; });

            for (auto [l, v] : { std::pair (ticksPerBeat / 4, velocity), std::pair (length, 100), std::pair (length, velocity) })
                if (const auto header = settings (l, v); ! header.empty())
                    if (const auto other = headerName (lane->name) + header + ": " + melody (l, v); other.size() < line.size()) line = other;
        }

        lines.push_back (line);
    }

    std::string text;
    for (auto& line : lines) text += (text.empty() ? "" : "\n") + line;
    return text;
}
}
