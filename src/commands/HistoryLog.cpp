#include "HistoryLog.h"

namespace daw::commands
{
namespace
{
constexpr std::size_t maxChanges = 30, maxScriptBytes = 16 * 1024;

const juce::Identifier logType ("HISTORY"), stepType ("STEP"), number ("n"), time ("time"), author ("author"), label ("label"), changes ("changes"), more ("more"), script ("script"), reversal ("reversal"), undone ("undone");

juce::String toJuce (const std::string& text)               { return juce::String (juce::CharPointer_UTF8 (text.c_str())); }

/** Cuts between two characters, never inside one. */
std::string shortened (const std::string& text)
{
    if (text.size() <= maxScriptBytes) return text;
    auto end = maxScriptBytes;
    while (end > 0 && ((unsigned char) text[end] & 0xc0) == 0x80) --end;
    return text.substr (0, end) + "\n# cut here";
}
}

const HistoryLog::Entry* HistoryLog::find (int wanted) const
{
    const auto entry = std::lower_bound (list.begin(), list.end(), wanted, [] (const Entry& e, int n) { return e.number < n; });
    return entry != list.end() && entry->number == wanted ? &*entry : nullptr;
}

void HistoryLog::add (const Step& step)
{
    Entry entry { list.empty() ? 1 : list.back().number + 1, step.revision, step.time, step.author, step.label, {}, 0, shortened (step.script), step.isReversal };
    const auto kept = std::min (step.changes.size(), maxChanges);
    for (std::size_t i = 0; i < kept; ++i) entry.changes.push_back (step.changes[i].toString());
    entry.moreChanges = (int) (step.changes.size() - kept);
    append (std::move (entry));
}

HistoryLog::Entry* HistoryLog::entryOf (int revision)
{
    for (auto e = list.rbegin(); e != list.rend() && e->revision != 0; ++e)
        if (e->revision == revision) return &*e;
    return nullptr;
}

void HistoryLog::setUndone (int revision, bool isUndone)
{
    if (auto* entry = entryOf (revision)) entry->isUndone = isUndone;
}

void HistoryLog::rename (int revision, const std::string& label)
{
    if (auto* entry = entryOf (revision)) entry->label = label;
}

void HistoryLog::append (Entry entry)
{
    list.push_back (std::move (entry));
    if (list.size() > (std::size_t) maxEntries) list.pop_front();
}

juce::ValueTree HistoryLog::toState() const
{
    juce::ValueTree state (logType);

    for (auto& e : list)
    {
        juce::StringArray lines;
        for (auto& c : e.changes) lines.add (toJuce (c));

        juce::ValueTree step (stepType);
        step.setProperty (number, e.number, nullptr);
        step.setProperty (time, e.time.toMilliseconds(), nullptr);
        step.setProperty (author, toJuce (e.author), nullptr);
        step.setProperty (label, toJuce (e.label), nullptr);
        if (! lines.isEmpty())          step.setProperty (changes, lines.joinIntoString ("\n"), nullptr);
        if (e.moreChanges > 0)          step.setProperty (more, e.moreChanges, nullptr);
        if (! e.script.empty())         step.setProperty (script, toJuce (e.script), nullptr);
        if (e.isReversal)               step.setProperty (reversal, true, nullptr);
        if (e.isUndone)                 step.setProperty (undone, true, nullptr);
        state.appendChild (step, nullptr);
    }

    return state;
}

HistoryLog HistoryLog::fromState (const juce::ValueTree& state)
{
    HistoryLog log;

    for (const auto& step : state)
    {
        Entry e { step[number], 0, juce::Time ((juce::int64) step[time]), step[author].toString().toStdString(), step[label].toString().toStdString(), {}, step[more], step[script].toString().toStdString(), step[reversal], step[undone] };
        for (auto& line : juce::StringArray::fromLines (step[changes].toString())) if (line.isNotEmpty()) e.changes.push_back (line.toStdString());

        // A file may have been edited by hand, and find relies on the order.
        if (e.number > (log.list.empty() ? 0 : log.list.back().number)) log.append (std::move (e));
    }

    return log;
}
}
