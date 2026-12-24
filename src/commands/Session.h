#pragma once

#include "commands/HistoryLog.h"
#include "commands/Registry.h"
#include "commands/TrackMemory.h"
#include <chrono>
#include <deque>
#include <set>

namespace daw::commands
{
class Renders;
class RenderJobs;

/** An open project that can be changed. All changes go through here, whoever makes them:
    each one becomes a named undo step and a new revision, or leaves no trace if it fails.

    Message thread only. */
class Session
{
public:
    /** When one project replaces another, its revisions can continue from the old one's. An agent
        that hasn't noticed can't then mistake one project for the other. */
    explicit Session (std::unique_ptr<Project>, int firstRevision = 0);
    ~Session();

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

        /** Where recordings of the song come from. Without it they are made while the script runs. */
        Renders* renders = nullptr;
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

        Committing makes one undo step and one revision. Canceling leaves no trace. Until then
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

    /** For an update that no single command makes, under the same rules. */
    Status updateGestureWith (const std::function<Status (Transaction&)>& body)      { return previewGesture (body); }

    struct PropertyValue { Ref object; std::string property, value; };
    Status updateGesture (const std::vector<PropertyValue>&);

    void commitGesture();
    void cancelGesture();
    bool isInGesture() const                { return gesture.has_value(); }

    //==============================================================================
    /** Trying a sound: the project plays it, and nothing else knows of it yet. Each one that is tried
        takes the place of the one before, until one is kept or the trial is canceled.

        Nobody is locked out meanwhile. As long as nothing else happens, the trial isn't in the history, and
        canceling leaves no trace, not even in what can be redone. Once something else has been done, the
        trial is a step before it. Canceling is then a step as well, which sets back the track's sound,
        name and effects and leaves everything else alone. */
    struct Trial
    {
        int track = 0;
        std::string sound;                  // names the step if it is kept
        std::string soundBefore;            // names the step that sets it back
        Author author = "user";
    };

    /** The change may touch this track, or for a group those in it, and their devices and modulators, and nothing
        else. If it fails, the trial is over and the track is as it was before. */
    Status tryOut (const Trial&, const std::function<Status (Transaction&)>& change);

    /** Makes the sound that is tried a step of the history, named after it. */
    Status keepTrial();
    Status cancelTrial();

    /** Null if nothing is being tried. Undo ends a trial too, and so does deleting the track, which then has its sound from before if it comes back. */
    const Trial* trial() const              { return tried ? &tried->what : nullptr; }

    /** Takes a trial out of a copy of the project's state, for files: they hold the sound from before. */
    juce::ValueTree withoutTrial (juce::ValueTree state) const;

    /** For what is written to the undo manager and taken back at once, as the engine does with a recording. A
        gesture is over then, and a trial stands aside if there is something to redo. */
    void beginPassingWork();
    void endPassingWork();

    //==============================================================================
    bool canUndo() const                    { return ! undoSteps.empty(); }
    bool canRedo() const                    { return ! redoSteps.empty(); }

    /** An agent may only undo its own work, so it can't take back the user's by accident. During a recording neither
        works, because they could take away the track or the tempo that it is for. */
    Status undo (const Author& author = "user");
    Status redo (const Author& author = "user");

    /** Makes steps of changes that wait to become one, such as of a knob in a plugin's window. Undo and redo do so themselves. */
    void finishChanges()                                { listeners.call ([] (Listener& l) { l.aboutToUndo(); }); }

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

        /** Undo or redo is next. Whoever has a change that isn't a step yet makes it one now. */
        virtual void aboutToUndo() {}

        /** A gesture moved on. The changes include taking back its previous update. */
        virtual void projectPreviewed (const std::vector<Change>&) {}
    };

    /** For scripts that record parts of the song. */
    RenderJobs& renderJobs();

    void addListener (Listener* l)          { listeners.add (l); }
    void removeListener (Listener* l)       { listeners.remove (l); }

private:
    std::unique_ptr<Project> content;
    std::unique_ptr<RenderJobs> jobs;           // once there was one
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

    struct Tried
    {
        Trial what;
        std::function<Status (Transaction&)> change;
        TrackMemory before, after;
        juce::NamedValueSet refCounters;            // so that trying doesn't use up a ref each time
        std::vector<Change> changes;
        bool didSomething = false;                  // it may be the sound that was there
        int revision = 0;                           // of its step, once something else was done after it
    };

    std::optional<Tried> tried;

    struct Aside { Trial what; std::function<Status (Transaction&)> change; };
    std::optional<Aside> aside;                     // the trial, while it would stand in the way of something

    Result<Outcome> transact (const std::string& label, const Author&, std::optional<int> base, const std::function<Status (Transaction&)>&, const std::string& script = {}, bool isTrial = false);
    void addStep (Step);
    bool isTrialLast() const                { return tried && tried->revision == 0; }
    std::vector<Change> takeTrialBack();
    void settleTrial();
    Status checkTrial (const Transaction&, int track) const;

    void setTrialAside();
    void bringTrialBack();
    bool isRecording() const;

    /** Something that a trial would stand in the way of. */
    template <class Work>
    auto withoutTrialMeanwhile (Work&& work)
    {
        const te::TransportControl::ReallocationInhibitor rebuildOnce (content->edit().getTransport());
        setTrialAside();
        auto result = work();
        bringTrialBack();
        return result;
    }

    void addToHistory (Step);
    void forgetDroppedSteps();
    Status previewGesture (const std::function<Status (Transaction&)>&);
    std::vector<Change> revertGesture();
};
}
