#pragma once

#include "commands/Transaction.h"

namespace daw::commands
{
/** Who made a change: "user" or the name of an agent. */
using Author = std::string;

/** One entry in the project's history. */
struct Step
{
    int revision = 0;
    Author author;
    std::string label;
    std::vector<Change> changes;
    std::string script {};              // what was run, if it was a script
    juce::Time time = juce::Time::getCurrentTime();
    bool isReversal = false;            // an undo or a redo
};

/** A lasting record of the steps, undone ones included. It is saved with the project, so it also
    tells what happened before it was opened. */
class HistoryLog
{
public:
    struct Entry
    {
        int number = 0;                 // h1, h2 ... never reused
        int revision = 0;               // 0 if it was made before the project was opened
        juce::Time time;
        Author author;
        std::string label;
        std::vector<std::string> changes;
        int moreChanges = 0;            // that were left out
        std::string script;
        bool isReversal = false;
        bool isUndone = false;
    };

    const std::deque<Entry>& entries() const        { return list; }

    /** Null if there is none, or it was too long ago. */
    const Entry* find (int number) const;

    void add (const Step&);
    void setUndone (int revision, bool);

    /** For the project's file. The oldest entries go once there are more than this. */
    static constexpr int maxEntries = 2000;
    juce::ValueTree toState() const;
    static HistoryLog fromState (const juce::ValueTree&);

private:
    std::deque<Entry> list;

    void append (Entry);
};
}
