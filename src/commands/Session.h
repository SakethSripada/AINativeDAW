#pragma once

#include "commands/HistoryLog.h"
#include "commands/Registry.h"
#include <chrono>
#include <deque>
#include <set>

namespace daw::commands
{
/** An open project that can be changed. All changes go through here, whoever makes them:
    each one becomes a named undo step and a new revision, or leaves no trace if it fails.

    Message thread only. */
class Session
{
public:
    /** When one project replaces another, its revisions can continue from the old one's. An agent
        that hasn't noticed can't then mistake one project for the other. */
    explicit Session (std::unique_ptr<Project>, int firstRevision = 0);

    const Project& project() const          { return *content; }
    int revision() const                    { return currentRevision; }

    /** Fails if the project had no such revision, or it is too long ago to know what followed. */
    Status canCompareWith (int revision) const;

    /** Fails if someone else has changed the same things since a revision. */
    Status checkConflicts (const std::vector<Change>&, const Author&, int base) const;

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
        std::function<bool (const juce::File&)> mayWriteFile;       // see Transaction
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

    /** Runs one command with typed arguments. The label is what the history says; without one it is the command's id. */
    template <class Command>
    Result<typename Command::Out> perform (const typename Command::Args& args, const Author& author = "user", const std::string& label = std::string (Command::id))
    {
        std::optional<Result<typename Command::Out>> result;

        const auto outcome = transact (label, author, {}, [&] (Transaction& t) -> Status
        {
            result = Command::run (t, args);
            if (! *result) return result->error();
            return Ok {};
        });

        if (! outcome) return outcome.error();
        return *result;
    }

    /** For changes that no single command makes. The same rules hold: one undo step, or no trace. */
    Result<Outcome> apply (const std::string& label, const Author& author, const std::function<Status (Transaction&)>& body)
    {
        return transact (label, author, {}, body);
    }

    Status setProperty (Ref, std::string_view property, const std::string& value, const Author& author = "user");

    //==============================================================================
    /** A gesture is one change made in many small steps, such as a drag. Each update replaces
        the one before it and starts from how the project was at begin, so commands are given
        totals rather than increments. Listeners hear projectPreviewed for each update.

        Committing makes one undo step and one revision. Cancelling leaves no trace. Until then
        every other change is refused, whoever makes it. Playback is rebuilt at the end; fader
        moves are heard at once. */
    Status beginGesture (const std::string& label, const Author& author = "user");

    /** If the command fails, the project is as it was at begin and the gesture stays open. */
    template <class Command>
    Result<typename Command::Out> updateGesture (const typename Command::Args& args)
    {
        std::optional<Result<typename Command::Out>> result;

        const auto status = previewGesture ([&] (Transaction& t) -> Status
        {
            result = Command::run (t, args);
            if (! *result) return result->error();
            return Ok {};
        });

        if (! status) return status.error();
        return *result;
    }

    struct PropertyValue { Ref object; std::string property, value; };
    Status updateGesture (const std::vector<PropertyValue>&);

    void commitGesture();
    void cancelGesture();
    bool isInGesture() const                { return gesture.has_value(); }

    //==============================================================================
    bool canUndo() const                    { return ! undoSteps.empty(); }
    bool canRedo() const                    { return ! redoSteps.empty(); }

    /** An agent may only undo its own work, so it can't take back the user's by accident. */
    Status undo (const Author& author = "user");
    Status redo (const Author& author = "user");

    /** What undo would take back, oldest first. */
    const std::vector<Step>& undoableSteps() const      { return undoSteps; }

    /** What redo would bring back, the next one last. */
    const std::vector<Step>& redoableSteps() const      { return redoSteps; }

    /** Steps after a revision, oldest first. The history keeps the latest thousand. */
    std::vector<Step> stepsSince (int revision) const;

    /** Everything that was done, also before the project was opened if its log was handed over. */
    const HistoryLog& log() const                       { return record; }
    void continueLog (HistoryLog earlier)               { record = std::move (earlier); }

    struct Listener
    {
        virtual ~Listener() = default;
        virtual void projectChanged (const Step&) = 0;

        /** A gesture moved on. The changes include taking back its previous update. */
        virtual void projectPreviewed (const std::vector<Change>&) {}
    };

    void addListener (Listener* l)          { listeners.add (l); }
    void removeListener (Listener* l)       { listeners.remove (l); }

private:
    std::unique_ptr<Project> content;
    const int firstRevision;
    int currentRevision;
    std::vector<Step> undoSteps, redoSteps;     // mirrors the edit's undo manager
    std::deque<Step> history;
    HistoryLog record;
    juce::ListenerList<Listener> listeners;

    struct Gesture
    {
        Gesture (std::string l, Author a, const Project& p)
            : label (std::move (l)), author (std::move (a)), refCounters (p.refCounters()), rebuildAtEnd (p.edit().getTransport()) {}

        std::string label;
        Author author;
        std::vector<Change> changes;                // made by the latest update
        juce::NamedValueSet refCounters;            // so that updates don't use up a ref each
        te::TransportControl::ReallocationInhibitor rebuildAtEnd;
    };

    std::optional<Gesture> gesture;

    Result<Outcome> transact (const std::string& label, const Author&, std::optional<int> base, const std::function<Status (Transaction&)>&, const std::string& script = {});
    void addStep (const std::string& label, const Author&, const std::vector<Change>&, const std::string& script = {});
    void addToHistory (Step);
    void forgetDroppedSteps();
    Status previewGesture (const std::function<Status (Transaction&)>&);
    std::vector<Change> revertGesture();
};
}
