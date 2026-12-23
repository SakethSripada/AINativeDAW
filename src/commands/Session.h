#pragma once

#include "commands/Registry.h"
#include <chrono>
#include <deque>
#include <set>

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
};

/** An open project that can be changed. All changes go through here, whoever makes them:
    each one becomes a named undo step and a new revision, or leaves no trace if it fails.

    Message thread only. */
class Session
{
public:
    explicit Session (std::unique_ptr<Project>);

    const Project& project() const          { return *content; }
    int revision() const                    { return currentRevision; }

    //==============================================================================
    enum class Mode { apply, check };

    struct ScriptOptions
    {
        std::string label;
        Author author = "user";
        Mode mode = Mode::apply;            // check reports what would happen and changes nothing
        std::optional<int> base;            // fail if someone else changed the same things after this revision
        std::set<std::string> groups;       // run only these "## titles"; empty runs everything

        /** Gives up between two lines once this much time has passed. The interface can't
            respond while a script runs, so scripts from outside need a limit. */
        std::optional<std::chrono::milliseconds> timeLimit;

        /** Which files the script may use. Unset means any. */
        std::function<bool (const juce::File&)> mayUseFile;
    };

    struct Outcome
    {
        int revision = 0;
        std::vector<Change> changes;
        std::vector<std::string> notices;
        Bindings bindings;                  // refs of the objects that the script named

        std::string toString() const;
    };

    /** Runs a script as one undo step. If any line fails, none of it applies. */
    Result<Outcome> run (const std::string& script, const ScriptOptions&);

    /** Runs one command with typed arguments. */
    template <class Command>
    Result<typename Command::Out> perform (const typename Command::Args& args, const Author& author = "user")
    {
        std::optional<Result<typename Command::Out>> result;

        const auto outcome = transact (std::string (Command::id), author, {}, [&] (Transaction& t) -> Status
        {
            result = Command::run (t, args);
            if (! *result) return result->error();
            return Ok {};
        });

        if (! outcome) return outcome.error();
        return *result;
    }

    Status setProperty (Ref, std::string_view property, const std::string& value, const Author& author = "user");

    //==============================================================================
    bool canUndo() const                    { return ! undoSteps.empty(); }
    bool canRedo() const                    { return ! redoSteps.empty(); }

    /** An agent may only undo its own work, so it can't take back the user's by accident. */
    Status undo (const Author& author = "user");
    Status redo (const Author& author = "user");

    /** Steps after a revision, oldest first. The history keeps the latest thousand. */
    std::vector<Step> stepsSince (int revision) const;

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void projectChanged (const Step&) = 0;
    };

    void addListener (Listener* l)          { listeners.add (l); }
    void removeListener (Listener* l)       { listeners.remove (l); }

private:
    std::unique_ptr<Project> content;
    int currentRevision = 0;
    std::vector<Step> undoSteps, redoSteps;     // mirrors the edit's undo manager
    std::deque<Step> history;
    juce::ListenerList<Listener> listeners;

    Result<Outcome> transact (const std::string& label, const Author&, std::optional<int> base, const std::function<Status (Transaction&)>&);
    Status checkConflicts (const std::vector<Change>&, const Author&, int base) const;
    void addToHistory (Step);
};
}
